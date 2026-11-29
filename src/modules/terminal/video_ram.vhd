--------------------------------------------------------------------------------
--  video_ram.vhd : character RAM of the screen
--
--  1024 cells of 6 bits (40 x 24 = 960 are used).  One clock, one write port
--  (the terminal) and one read port (the video).  The read is synchronous : the
--  data is there one clock after the address.  It becomes a block RAM.
--------------------------------------------------------------------------------
library ieee;
    use ieee.std_logic_1164.all;
    use ieee.numeric_std.all;

entity video_ram is
    port (
        clock : in  std_logic;
        we    : in  std_logic;                       -- write enable, active high
        waddr : in  std_logic_vector(9 downto 0);
        wdata : in  std_logic_vector(5 downto 0);
        raddr : in  std_logic_vector(9 downto 0);
        rdata : out std_logic_vector(5 downto 0)
    );
end entity video_ram;

architecture rtl of video_ram is

    type ram_type is array (0 to 1023) of std_logic_vector(5 downto 0);
    signal ram : ram_type := (others => (others => '0'));

begin

    process (clock)
    begin
        if rising_edge(clock) then
            if we = '1' then
                ram(to_integer(unsigned(waddr))) <= wdata;
            end if;
            rdata <= ram(to_integer(unsigned(raddr)));
        end if;
    end process;

end architecture rtl;
