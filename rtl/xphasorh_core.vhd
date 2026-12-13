-- ================================================================================ --
-- Xphasorh - harmonic phasors for protection relays, portable core                --
-- -------------------------------------------------------------------------------- --
-- Per channel and sample, phh.push updates three exact one-cycle sliding DFTs      --
--   S[b] += (x - x[n-NS]) * T[(m * k[b]) mod NS]      b = 0, 1, 2                  --
-- for the harmonic orders k[b] (default 1, 2, 5: fundamental, 2nd-harmonic inrush  --
-- restraint and 5th-harmonic overexcitation restraint of transformer differential  --
-- protection). Integer arithmetic: no recursive drift.                             --
-- Semantics: docs/spec.md, golden model: tests/xphasorh_ref.py.                    --
--                                                                                  --
-- Ports: start_i one cycle, op_i = funct3, rs1_i/rs2_i operands; result_o is valid --
-- when valid_o = '1' (one cycle), 5 cycles after start for every operation.        --
-- Memories: delay line NCH*2^ceil(log2 NS) x 16 bit, accumulators NCH x 288 bit,   --
-- twiddle ROM NS x 32 bit, read on three ports (computed with ieee.math_real).     --
--                                                                                  --
-- Copyright 2026 ExtenSilica. SPDX-License-Identifier: Apache-2.0                  --
-- ================================================================================ --

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use ieee.math_real.all;

entity xphasorh_core is
  generic (
    NS  : natural range 2 to 256 := 80;  -- samples per nominal cycle (window length)
    NCH : natural range 1 to 16  := 8    -- channels, power of two
  );
  port (
    clk_i    : in  std_ulogic;
    rstn_i   : in  std_ulogic;
    start_i  : in  std_ulogic;
    op_i     : in  std_ulogic_vector(2 downto 0);   -- 0 push, 1 tick, 2 rd, 3 sync
    rs1_i    : in  std_ulogic_vector(31 downto 0);
    rs2_i    : in  std_ulogic_vector(31 downto 0);
    result_o : out std_ulogic_vector(31 downto 0);
    valid_o  : out std_ulogic
  );
end entity;

architecture xphasorh_core_rtl of xphasorh_core is

  function clog2(n : natural) return natural is
    variable r : natural := 0;
  begin
    while (2 ** r) < n loop r := r + 1; end loop;
    return r;
  end function;

  constant MB : natural := clog2(NS);   -- phase / order / index bits
  constant CB : natural := clog2(NCH);  -- channel bits

  type tw_t is array (0 to NS - 1) of std_ulogic_vector(31 downto 0);
  function mk_tw return tw_t is
    variable t : tw_t;
    variable a : real;
  begin
    for i in 0 to NS - 1 loop
      a := 2.0 * MATH_PI * real(i) / real(NS);
      t(i) := std_ulogic_vector(to_signed(integer(round(32767.0 * cos(a))), 16)) &
              std_ulogic_vector(to_signed(integer(round(-32767.0 * sin(a))), 16));
    end loop;
    return t;
  end function;
  constant TW : tw_t := mk_tw;

  type idx3_t is array (0 to 2) of unsigned(MB - 1 downto 0);
  function kdef return idx3_t is                -- default orders 1, 2, 5; >= NS -> 0
    variable r : idx3_t;
    constant D : integer_vector(0 to 2) := (1, 2, 5);
  begin
    for b in 0 to 2 loop
      if D(b) < NS then r(b) := to_unsigned(D(b), MB); else r(b) := (others => '0'); end if;
    end loop;
    return r;
  end function;
  constant KD : idx3_t := kdef;

  function ord(f : std_ulogic_vector(7 downto 0)) return unsigned is
  begin
    if to_integer(unsigned(f)) < NS then return resize(unsigned(f), MB); end if;
    return to_unsigned(0, MB);
  end function;

  function packk(k : idx3_t) return std_ulogic_vector is
    variable r : std_ulogic_vector(23 downto 0) := (others => '0');
  begin
    for b in 0 to 2 loop
      r(8 * b + 7 downto 8 * b) := std_ulogic_vector(resize(k(b), 8));
    end loop;
    return r;
  end function;

  type ring_t is array (0 to NCH * (2 ** MB) - 1) of std_ulogic_vector(15 downto 0);
  type acc_t  is array (0 to NCH - 1) of std_ulogic_vector(287 downto 0);
  signal ring : ring_t;
  signal accm : acc_t;

  -- control state
  signal m_r    : unsigned(MB - 1 downto 0);
  signal fill_r : unsigned(MB downto 0);                -- 0..NS
  signal k_r    : idx3_t;                               -- harmonic orders
  signal ix_r   : idx3_t;                               -- twiddle indices (m * k) mod NS
  signal zs     : std_ulogic_vector(NCH - 1 downto 0);  -- lazy clear: stored value reads as 0

  -- operation registers (one operation in flight)
  signal p      : std_ulogic_vector(4 downto 1);
  signal op_r   : std_ulogic_vector(2 downto 0);
  signal rs1_r  : std_ulogic_vector(31 downto 0);
  signal ch_r   : natural range 0 to NCH - 1;
  signal mo_r   : unsigned(MB - 1 downto 0);
  signal full_r : std_ulogic;
  signal ring_q : std_ulogic_vector(15 downto 0);
  signal acc_q  : std_ulogic_vector(287 downto 0);
  type tw3_t is array (0 to 2) of std_ulogic_vector(31 downto 0);
  signal tw_q, tw_r : tw3_t;
  signal old_r  : signed(15 downto 0);
  signal d_r    : signed(16 downto 0);
  type s48x6_t is array (0 to 5) of signed(47 downto 0);     -- 2b = re, 2b+1 = im
  type p33x6_t is array (0 to 5) of signed(32 downto 0);
  signal s_r    : s48x6_t;
  signal pr_r   : p33x6_t;
  signal res_r  : std_ulogic_vector(31 downto 0);
  signal valid_r : std_ulogic;

  function chan(v : std_ulogic_vector(31 downto 0)) return natural is
  begin
    if CB = 0 then return 0; end if;
    return to_integer(unsigned(v(CB - 1 downto 0)));
  end function;

begin

  -- memories: synchronous read at issue, write in the pipeline ---------------------
  ring_mem: process(clk_i)
  begin
    if rising_edge(clk_i) then
      if (p(1) = '1') and (op_r = "000") then
        ring(ch_r * (2 ** MB) + to_integer(mo_r)) <= rs1_r(15 downto 0);
      end if;
      ring_q <= ring(chan(rs2_i) * (2 ** MB) + to_integer(m_r));
    end if;
  end process;

  acc_mem: process(clk_i)
    variable w : std_ulogic_vector(287 downto 0);
  begin
    if rising_edge(clk_i) then
      if (p(4) = '1') and (op_r = "000") then
        for j in 0 to 5 loop
          w(48 * j + 47 downto 48 * j) := std_ulogic_vector(s_r(j));
        end loop;
        accm(ch_r) <= w;
      end if;
      acc_q <= accm(chan(rs2_i));
    end if;
  end process;

  tw_rom: process(clk_i)
  begin
    if rising_edge(clk_i) then
      for b in 0 to 2 loop
        tw_q(b) <= TW(to_integer(ix_r(b)));
      end loop;
    end if;
  end process;

  -- control and datapath ------------------------------------------------------------
  ctrl: process(rstn_i, clk_i)
    variable sum : unsigned(MB downto 0);
    variable b   : natural range 0 to 3;
    variable sel : signed(47 downto 0);
  begin
    if rstn_i = '0' then
      m_r <= (others => '0'); fill_r <= (others => '0');
      k_r <= KD; ix_r <= (others => (others => '0'));
      zs <= (others => '1');
      p <= (others => '0'); valid_r <= '0';
      op_r <= (others => '0'); rs1_r <= (others => '0'); ch_r <= 0; mo_r <= (others => '0');
      full_r <= '0'; old_r <= (others => '0'); d_r <= (others => '0');
      s_r <= (others => (others => '0')); pr_r <= (others => (others => '0'));
      tw_r <= (others => (others => '0')); res_r <= (others => '0');
    elsif rising_edge(clk_i) then
      p <= p(3 downto 1) & start_i;
      valid_r <= p(4);

      -- E0: issue --------------------------------------------------------------------
      if start_i = '1' then
        op_r <= op_i; rs1_r <= rs1_i; ch_r <= chan(rs2_i); mo_r <= m_r;
        if fill_r = NS then full_r <= '1'; else full_r <= '0'; end if;
        case op_i is
          when "001" =>                                     -- tick
            if m_r = NS - 1 then m_r <= (others => '0'); res_r <= (others => '0');
            else m_r <= m_r + 1; res_r <= std_ulogic_vector(resize(m_r + 1, 32)); end if;
            for j in 0 to 2 loop
              sum := resize(ix_r(j), MB + 1) + resize(k_r(j), MB + 1);
              if sum >= NS then sum := sum - NS; end if;
              ix_r(j) <= sum(MB - 1 downto 0);
            end loop;
            if fill_r /= NS then fill_r <= fill_r + 1; end if;
          when "011" =>                                     -- sync
            res_r <= x"00" & packk(k_r);
            if rs1_i(23 downto 0) = x"000000" then k_r <= KD;
            else
              k_r(0) <= ord(rs1_i(7 downto 0));
              k_r(1) <= ord(rs1_i(15 downto 8));
              k_r(2) <= ord(rs1_i(23 downto 16));
            end if;
            m_r <= (others => '0'); ix_r <= (others => (others => '0'));
            fill_r <= (others => '0'); zs <= (others => '1');
          when others => null;
        end case;
      end if;

      -- E1: memory data available --------------------------------------------------------
      if p(1) = '1' then
        tw_r <= tw_q;
        if full_r = '1' then old_r <= signed(ring_q); d_r <= resize(signed(rs1_r(15 downto 0)), 17) - signed(ring_q);
        else old_r <= (others => '0'); d_r <= resize(signed(rs1_r(15 downto 0)), 17); end if;
        for j in 0 to 5 loop
          if zs(ch_r) = '1' then s_r(j) <= (others => '0');
          else s_r(j) <= signed(acc_q(48 * j + 47 downto 48 * j)); end if;
        end loop;
      end if;

      -- E2: products / read select -------------------------------------------------------
      if p(2) = '1' then
        for j in 0 to 2 loop
          pr_r(2 * j)     <= d_r * signed(tw_r(j)(31 downto 16));
          pr_r(2 * j + 1) <= d_r * signed(tw_r(j)(15 downto 0));
        end loop;
        if op_r = "000" then
          res_r <= std_ulogic_vector(resize(old_r, 32));
        elsif op_r = "010" then
          b := to_integer(unsigned(rs1_r(2 downto 1)));
          if b = 3 then
            if rs1_r(0) = '1' then
              res_r <= packk(k_r) & std_ulogic_vector(resize(m_r, 8));
            else
              res_r <= (others => '0');
              res_r(15 downto 0) <= std_ulogic_vector(to_unsigned(NS, 16));
              res_r(23 downto 16) <= std_ulogic_vector(to_unsigned(NCH, 8));
              if fill_r = NS then res_r(31) <= '1'; end if;
            end if;
          else
            if rs1_r(0) = '1' then sel := s_r(2 * b + 1); else sel := s_r(2 * b); end if;
            if rs1_r(3) = '1' then res_r <= std_ulogic_vector(resize(sel(47 downto 32), 32));
            else res_r <= std_ulogic_vector(sel(31 downto 0)); end if;
          end if;
        end if;
      end if;

      -- E3: accumulate -------------------------------------------------------------------
      if p(3) = '1' then
        for j in 0 to 5 loop
          s_r(j) <= s_r(j) + resize(pr_r(j), 48);
        end loop;
      end if;

      -- E4: write-back (acc_mem), clear flag ---------------------------------------------
      if (p(4) = '1') and (op_r = "000") then
        zs(ch_r) <= '0';
      end if;
    end if;
  end process;

  result_o <= res_r when valid_r = '1' else (others => '0');
  valid_o  <= valid_r;

end architecture;
