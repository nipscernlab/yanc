-- sv1_tb.v in VHDL: the same lines, in sv1_vhdl.txt
library ieee; use ieee.std_logic_1164.all; use std.textio.all;
entity sv1_tb is end entity;
architecture sim of sv1_tb is
  signal clk : std_logic := '0';
  signal y : std_logic_vector(31 downto 0);
begin
  u : entity work.sv1 port map (clk => clk, y => y);
  process
    file f : text open write_mode is "sv1_vhdl.txt";
    variable l : line;
  begin
    wait for 1 ns;
    for i in 1 to 3000 loop
      wait for 5 ns; clk <= '1'; wait for 1 ns;
      for b in 31 downto 0 loop
        if y(b) = '1' then write(l, character'('1')); else write(l, character'('0')); end if;
      end loop;
      writeline(f, l);
      wait for 4 ns; clk <= '0';
    end loop;
    wait;
  end process;
end architecture;
