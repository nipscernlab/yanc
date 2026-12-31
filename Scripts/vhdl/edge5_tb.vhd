-- edge5.v in VHDL: 16 writes, of which the last 11 go past the end and must be
-- dropped, then 8 reads, the last 3 past the end (what they give is not checked)
library ieee; use ieee.std_logic_1164.all; use ieee.numeric_std.all;
entity edge5_tb is end entity;
architecture sim of edge5_tb is
  signal clk, wr : std_logic := '0';
  signal a : std_logic_vector(2 downto 0) := "000";
  signal wa : std_logic_vector(3 downto 0) := "0000";
  signal d, q : std_logic_vector(7 downto 0) := x"00";
begin
  u : entity work.edge5 port map (clk => clk, wr => wr, a => a, wa => wa, d => d, q => q);
  process
    procedure tick is begin wait for 5 ns; clk <= '1'; wait for 5 ns; clk <= '0'; end procedure;
  begin
    wr <= '1';
    for i in 0 to 15 loop
      wa <= std_logic_vector(to_unsigned(i, 4)); d <= std_logic_vector(to_unsigned(100 + i, 8)); tick;
    end loop;
    wr <= '0';
    for i in 0 to 7 loop
      a <= std_logic_vector(to_unsigned(i, 3)); tick;
      if i < 5 then assert to_integer(unsigned(q)) = 100 + i report "edge5: word " & integer'image(i) severity failure; end if;
    end loop;
    wait;
  end process;
end architecture;
