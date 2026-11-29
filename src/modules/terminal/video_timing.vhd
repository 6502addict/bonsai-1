--------------------------------------------------------------------------------
--  video_timing.vhd : PAL or NTSC timing for a 40 x 24 text screen
--
--  The clock is 27 MHz and a dot lasts 4 clocks, so the dot clock is 6.75 MHz :
--
--                 dots per line   line         lines   frames per second
--      PAL           432          64.00 us      312         50.08
--      NTSC          429          63.56 us      262         60.06
--
--  A character is 8 dots wide (40 x 8 = 320 dots) and 9 lines high : 8 lines of
--  the glyph and one blank line (24 x 9 = 216 lines).  The picture is not
--  interlaced.
--
--  What happens during the 4 clocks of a dot (phase 0 to 3) :
--      phase 0   fetch_addr is set        : the character cell to read
--      phase 1   the character RAM gives its data
--      phase 2   the character ROM gives the dots of the line
--      phase 3   dot_end : the shifter takes the next dot, or the next character
--  so one character is read during the last dot of the previous one.
--
--  start_base is the first cell of the top line : the terminal changes it to
--  scroll, nothing is copied.  It is read at the first line of the text.
--
--  sync is the composite sync, active low.  During the 3 lines of the vertical
--  sync it is low, except for the short pulse of each line, as the TV wants.
--------------------------------------------------------------------------------
library ieee;
    use ieee.std_logic_1164.all;
    use ieee.numeric_std.all;

entity video_timing is
    generic (
        PAL : boolean := true                            -- false : NTSC
    );
    port (
        clock      : in  std_logic;
        reset_n    : in  std_logic;
        start_base : in  std_logic_vector(9 downto 0);   -- first cell of the top line

        sync       : out std_logic;                      -- composite sync, active low
        window     : out std_logic;                      -- on a dot of a glyph line
        scan       : out std_logic_vector(2 downto 0);   -- line inside the character (0 to 7)
        fetch_addr : out std_logic_vector(9 downto 0);   -- character cell to read
        dot_end    : out std_logic;                      -- last clock of a dot
        cell_load  : out std_logic;                      -- with dot_end : next dot starts a character
        blink      : out std_logic                       -- for the cursor
    );
end entity video_timing;

architecture rtl of video_timing is

    function pick (pal_value : integer; ntsc_value : integer) return integer is
    begin
        if PAL then
            return pal_value;
        else
            return ntsc_value;
        end if;
    end function pick;

    -- horizontal, in dots
    constant H_TOTAL    : integer := pick(432, 429);
    constant H_SYNC_AT  : integer := pick(11, 10);       -- after the front porch
    constant H_SYNC_LEN : integer := 32;                 -- 4.74 us
    constant H_TEXT_AT  : integer := pick(96, 91);       -- first dot of the text
    constant H_TEXT_END : integer := H_TEXT_AT + 320;

    -- vertical, in lines
    constant V_TOTAL    : integer := pick(312, 262);
    constant V_SYNC_LEN : integer := 3;                  -- lines 0, 1 and 2
    constant V_TEXT_AT  : integer := pick(58, 29);       -- first line of the text
    constant V_TEXT_END : integer := V_TEXT_AT + 216;

    constant COLUMNS    : integer := 40;
    constant SCREEN     : integer := 960;                -- 40 x 24 cells

    signal cell_load_i : std_logic;

    -- the first cell of the next line of characters, after the last one : the first
    function next_row (base : integer) return integer is
    begin
        if base >= SCREEN - COLUMNS then
            return 0;
        else
            return base + COLUMNS;
        end if;
    end function next_row;

begin
    cell_load <= cell_load_i;

    process (clock, reset_n)
        variable phase    : integer range 0 to 3;
        variable hpos     : integer range 0 to H_TOTAL - 1;   -- dot in the line
        variable vpos     : integer range 0 to V_TOTAL - 1;   -- line in the frame
        variable cell_dot : integer range 0 to 7;             -- dot in the character
        variable column   : integer range 0 to 63;            -- character to read
        variable scan_v   : integer range 0 to 8;             -- 8 is the blank line
        variable base     : integer range 0 to SCREEN - 1;    -- first cell of the line of characters
        variable in_text  : boolean;
        variable frames   : unsigned(4 downto 0);
        variable hs_pulse : boolean;
        variable vs_pulse : boolean;
    begin
        if reset_n = '0' then
            phase       := 0;
            hpos        := 0;
            vpos        := 0;
            cell_dot    := 0;
            column      := 0;
            scan_v      := 0;
            base        := 0;
            in_text     := false;
            frames      := (others => '0');
            sync        <= '1';
            window      <= '0';
            scan        <= (others => '0');
            fetch_addr  <= (others => '0');
            dot_end     <= '0';
            cell_load_i <= '0';
            blink       <= '0';

        elsif rising_edge(clock) then

            -- dot_end is high during the last clock of a dot
            if phase = 2 then
                dot_end <= '1';
            else
                dot_end <= '0';
            end if;

            -- the character cell to read, for the next load
            if phase = 0 then
                fetch_addr <= std_logic_vector(to_unsigned(base + column, 10));
            end if;

            if phase = 3 then
                -- this clock ends a dot : go to the next one
                if cell_load_i = '1' then
                    column := column + 1;                     -- the character was loaded
                end if;

                if hpos = H_TOTAL - 1 then
                    hpos := 0;
                    if vpos = V_TOTAL - 1 then
                        vpos   := 0;
                        frames := frames + 1;
                    else
                        vpos := vpos + 1;
                    end if;

                    -- the lines of characters : 8 glyph lines and one blank line
                    if vpos = V_TEXT_AT then
                        in_text := true;
                        scan_v  := 0;
                        base    := to_integer(unsigned(start_base));
                    elsif vpos = V_TEXT_END then
                        in_text := false;
                        scan_v  := 0;
                        base    := to_integer(unsigned(start_base));
                    elsif in_text then
                        if scan_v = 8 then
                            scan_v := 0;
                            base   := next_row(base);
                        else
                            scan_v := scan_v + 1;
                        end if;
                    end if;
                else
                    hpos := hpos + 1;
                end if;

                -- the dots of a character : the dot before the text is the last one
                -- of a character that is not there, it is used to read the first
                if hpos = H_TEXT_AT - 1 then
                    cell_dot := 7;
                    column   := 0;
                elsif cell_dot = 7 then
                    cell_dot := 0;
                else
                    cell_dot := cell_dot + 1;
                end if;

                if hpos >= H_TEXT_AT - 1 and hpos < H_TEXT_END and cell_dot = 7 then
                    cell_load_i <= '1';
                else
                    cell_load_i <= '0';
                end if;

                if hpos >= H_TEXT_AT and hpos < H_TEXT_END and in_text and scan_v < 8 then
                    window <= '1';
                else
                    window <= '0';
                end if;
                scan <= std_logic_vector(to_unsigned(scan_v mod 8, 3));

                -- sync : low during the pulse of a line, but the other way round
                -- during the 3 lines of the vertical sync
                hs_pulse := hpos >= H_SYNC_AT and hpos < H_SYNC_AT + H_SYNC_LEN;
                vs_pulse := vpos < V_SYNC_LEN;
                if hs_pulse = vs_pulse then
                    sync <= '1';
                else
                    sync <= '0';
                end if;

                blink <= frames(4);
            end if;

            if phase = 3 then
                phase := 0;
            else
                phase := phase + 1;
            end if;
        end if;
    end process;

end architecture rtl;
