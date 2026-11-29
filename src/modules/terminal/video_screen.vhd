--------------------------------------------------------------------------------
--  video_screen.vhd : a 40 x 24 text screen, composite video on two pins
--
--  The CPU side is one write port, like the display of the Apple 1 : give an
--  ASCII character with wr = '1' (one clock) and look at busy.  Everything
--  else (cursor, scroll, clear) is done here, see video_terminal.
--
--  Modules :
--      video_terminal   cursor, scroll, writes the character RAM
--      video_ram        the characters, 6 bits per cell
--      video_timing     PAL or NTSC timing and the cells to read
--      pal_charset_2513 the Apple-1 character ROM (64 characters of 8 x 8 dots)
--      video_shifter    the 8 dots of a character, one by one
--
--  Output : two pins and two resistors give the three levels of the composite
--  video (sync, black, white) :
--
--      sync  video    level
--       0      0      sync tip
--       1      0      black
--       1      1      white
--
--  video is always low while sync is low.  The cursor is a block that blinks
--  (it inverts the character under it).
--
--  The clock is 27 MHz : the timing is made for it (see video_timing).
--------------------------------------------------------------------------------
library ieee;
    use ieee.std_logic_1164.all;

entity video_screen is
    generic (
        PAL : boolean := true                            -- false : NTSC
    );
    port (
        clock   : in  std_logic;                         -- 27 MHz
        reset_n : in  std_logic;

        wr      : in  std_logic;                         -- write a character, one clock
        wdata   : in  std_logic_vector(6 downto 0);      -- ASCII
        busy    : out std_logic;
        clear_n : in  std_logic;                         -- clear the screen, one clock
        sync    : out std_logic;                         -- composite sync, active low
        video   : out std_logic                          -- dots, active high
    );
end entity video_screen;

architecture rtl of video_screen is

    component video_terminal is
        port (
            clock       : in  std_logic;
            reset_n     : in  std_logic;
            wr          : in  std_logic;
            wdata       : in  std_logic_vector(6 downto 0);
            clear_n     : in  std_logic;
            busy        : out std_logic;
            ram_we      : out std_logic;
            ram_addr    : out std_logic_vector(9 downto 0);
            ram_data    : out std_logic_vector(5 downto 0);
            cursor_addr : out std_logic_vector(9 downto 0);
            start_base  : out std_logic_vector(9 downto 0)
        );
    end component;

    component video_ram is
        port (
            clock : in  std_logic;
            we    : in  std_logic;
            waddr : in  std_logic_vector(9 downto 0);
            wdata : in  std_logic_vector(5 downto 0);
            raddr : in  std_logic_vector(9 downto 0);
            rdata : out std_logic_vector(5 downto 0)
        );
    end component;

    component video_timing is
        generic (
            PAL : boolean := true
        );
        port (
            clock      : in  std_logic;
            reset_n    : in  std_logic;
            start_base : in  std_logic_vector(9 downto 0);
            sync       : out std_logic;
            window     : out std_logic;
            scan       : out std_logic_vector(2 downto 0);
            fetch_addr : out std_logic_vector(9 downto 0);
            dot_end    : out std_logic;
            cell_load  : out std_logic;
            blink      : out std_logic
        );
    end component;

    component pal_charset_2513 is
        port (
            clock   : in  std_logic;
            rden    : in  std_logic;
            address : in  std_logic_vector(8 downto 0);
            q       : out std_logic_vector(7 downto 0)
        );
    end component;

    component video_shifter is
        port (
            clock : in  std_logic;
            load  : in  std_logic;
            shift : in  std_logic;
            data  : in  std_logic_vector(7 downto 0);
            pixel : out std_logic
        );
    end component;

    -- terminal -> RAM
    signal ram_we       : std_logic;
    signal ram_addr     : std_logic_vector(9 downto 0);
    signal ram_data     : std_logic_vector(5 downto 0);
    signal cursor_addr  : std_logic_vector(9 downto 0);
    signal start_base   : std_logic_vector(9 downto 0);

    -- timing
    signal timing_sync  : std_logic;
    signal window       : std_logic;
    signal scan         : std_logic_vector(2 downto 0);
    signal fetch_addr   : std_logic_vector(9 downto 0);
    signal dot_end      : std_logic;
    signal cell_load    : std_logic;
    signal blink        : std_logic;

    -- the path of one character : RAM -> ROM -> shifter
    signal char_code    : std_logic_vector(5 downto 0);
    signal rom_address  : std_logic_vector(8 downto 0);
    signal glyph        : std_logic_vector(7 downto 0);
    signal load         : std_logic;
    signal pixel        : std_logic;
    signal inverted     : std_logic;                     -- the cursor is on this character

begin

    terminal : video_terminal         port map (clock       => clock,
                                                reset_n     => reset_n,
                                                wr          => wr,
                                                wdata       => wdata,
                                                clear_n     => clear_n,
                                                busy        => busy,
                                                ram_we      => ram_we,
                                                ram_addr    => ram_addr,
                                                ram_data    => ram_data,
                                                cursor_addr => cursor_addr,
                                                start_base  => start_base);

    ram : video_ram                   port map (clock       => clock,
                                                we          => ram_we,
                                                waddr       => ram_addr,
                                                wdata       => ram_data,
                                                raddr       => fetch_addr,
                                                rdata       => char_code);

    timing : video_timing         generic map (PAL          => PAL)
                                     port map (clock        => clock,
                                                reset_n     => reset_n,
                                                start_base  => start_base,
                                                sync        => timing_sync,
                                                window      => window,
                                                scan        => scan,
                                                fetch_addr  => fetch_addr,
                                                dot_end     => dot_end,
                                                cell_load   => cell_load,
                                                blink       => blink);

    -- character ROM : 6 bits of character, 3 bits of line
    rom_address <= char_code & scan;

    charset : pal_charset_2513        port map (clock       => clock,
                                                rden        => '1',
                                                address     => rom_address,
                                                q           => glyph);

    load <= dot_end and cell_load;

    shifter : video_shifter           port map (clock       => clock,
                                                load        => load,
                                                shift       => dot_end,
                                                data        => glyph,
                                                pixel       => pixel);

    -- the cursor : the character that is loaded is inverted when it is under the cursor
    process (clock)
    begin
        if rising_edge(clock) then
            if load = '1' then
                if fetch_addr = cursor_addr and blink = '1' then
                    inverted <= '1';
                else
                    inverted <= '0';
                end if;
            end if;
        end if;
    end process;

    -- the outputs come from flip-flops
    process (clock, reset_n)
    begin
        if reset_n = '0' then
            sync  <= '1';
            video <= '0';
        elsif rising_edge(clock) then
            sync  <= timing_sync;
            video <= (pixel xor inverted) and window;
        end if;
    end process;

end architecture rtl;
