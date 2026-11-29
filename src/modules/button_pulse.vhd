--------------------------------------------------------------------------------
--  button_pulse.vhd : a push button to a single clock pulse
--
--  button_n is the pin (low when pressed).  It is synchronised to the clock,
--  and must stay the same for DEBOUNCE_MS before it is believed.  When the
--  button goes down, pulse_n is low during one clock.  Nothing happens when
--  the button is released, or while it is held.
--------------------------------------------------------------------------------
library ieee;
    use ieee.std_logic_1164.all;

entity button_pulse is
    generic (
        CLOCK_HZ    : integer := 27_000_000;
        DEBOUNCE_MS : integer := 10
    );
    port (
        clock    : in  std_logic;
        reset_n  : in  std_logic;
        button_n : in  std_logic;            -- the pin, low when pressed
        pulse_n  : out std_logic             -- low during one clock when pressed
    );
end entity button_pulse;

architecture rtl of button_pulse is

    constant LIMIT : integer := (CLOCK_HZ / 1000) * DEBOUNCE_MS;

    signal sync    : std_logic_vector(1 downto 0);   -- two flip-flops against metastability
    signal stable  : std_logic;                      -- the state we believe, '1' released
    signal counter : integer range 0 to LIMIT;

begin

    process (clock, reset_n)
    begin
        if reset_n = '0' then
            sync    <= "11";
            stable  <= '1';
            counter <= 0;
            pulse_n <= '1';

        elsif rising_edge(clock) then
            sync    <= sync(0) & button_n;
            pulse_n <= '1';

            if sync(1) = stable then
                counter <= 0;                        -- nothing new
            elsif counter = LIMIT - 1 then
                counter <= 0;                        -- the new state lasted long enough
                stable  <= sync(1);
                if sync(1) = '0' then
                    pulse_n <= '0';                  -- the button went down
                end if;
            else
                counter <= counter + 1;
            end if;
        end if;
    end process;

end architecture rtl;