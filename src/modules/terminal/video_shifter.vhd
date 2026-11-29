--------------------------------------------------------------------------------
--  video_shifter.vhd : the 8 dots of one character, shifted out one by one
--
--  load  : take the 8 dots of the next character (leftmost dot = bit 7)
--  shift : go to the next dot
--  Both are used on the last clock of a dot, so a dot lasts several clocks.
--------------------------------------------------------------------------------
library ieee;
    use ieee.std_logic_1164.all;

entity video_shifter is
    port (
        clock : in  std_logic;
        load  : in  std_logic;
        shift : in  std_logic;
        data  : in  std_logic_vector(7 downto 0);
        pixel : out std_logic
    );
end entity video_shifter;

architecture rtl of video_shifter is

    signal dots : std_logic_vector(7 downto 0) := (others => '0');

begin

    process (clock)
    begin
        if rising_edge(clock) then
            if load = '1' then
                dots <= data;
            elsif shift = '1' then
                dots <= dots(6 downto 0) & '0';
            end if;
        end if;
    end process;

    pixel <= dots(7);

end architecture rtl;