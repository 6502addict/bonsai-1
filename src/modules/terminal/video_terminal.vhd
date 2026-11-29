--------------------------------------------------------------------------------
--  video_terminal.vhd : what the Apple-1 display did, in logic
--
--  A character is written to the screen with wr = '1' and wdata (7 bits ASCII) :
--      0DH (CR)         the cursor goes to the start of the next line
--      20H to 7EH       the character is written, the cursor moves right ;
--                       lower case is shown as upper case (the font has 64
--                       characters, the Apple 1 had no lower case)
--      anything else    ignored (LF, ESC, DEL ...)
--  After the last column the cursor goes to the next line.  On the last line
--  the screen scrolls : the first line of the screen moves down by one line
--  (nothing is copied, see video_timing) and the new last line is cleared.
--
--  busy is high while the screen is cleared (the first 960 clocks after the
--  reset, and 40 clocks for each scroll).  A character that comes while busy is
--  lost, as on the Apple 1.  It is 37 ns per cell, so a program that sends
--  characters from a serial line never sees it.
--
--  The cells are numbered 0 to 959 : the line of characters n starts at 40 n.
--  The screen is a ring of 24 lines, "top" is the first one on the display.
--
--  The character code stored in the RAM is the 6 low bits of the ASCII code,
--  which is the order of the Apple-1 character ROM (@ A-Z [ \ ] ^ _ space ! ... ?).
--------------------------------------------------------------------------------
library ieee;
    use ieee.std_logic_1164.all;
    use ieee.numeric_std.all;

entity video_terminal is
    port (
        clock       : in  std_logic;
        reset_n     : in  std_logic;

        wr          : in  std_logic;                      -- write a character, one clock
        wdata       : in  std_logic_vector(6 downto 0);   -- ASCII
        clear_n     : in  std_logic;                      -- clear the screen and home the cursor
        busy        : out std_logic;

        ram_we      : out std_logic;                      -- to the character RAM
        ram_addr    : out std_logic_vector(9 downto 0);
        ram_data    : out std_logic_vector(5 downto 0);

        cursor_addr : out std_logic_vector(9 downto 0);   -- the cell of the cursor
        start_base  : out std_logic_vector(9 downto 0)    -- the first cell of the top line
    );
end entity video_terminal;

architecture rtl of video_terminal is

    constant COLUMNS   : integer := 40;
    constant ROWS      : integer := 24;
    constant SCREEN    : integer := COLUMNS * ROWS;         -- 960 cells

    constant SPACE     : std_logic_vector(5 downto 0) := "100000";   -- 20H
    constant CR        : std_logic_vector(6 downto 0) := "0001101";  -- 0DH
    constant DEL       : std_logic_vector(6 downto 0) := "1111111";  -- 7FH
    constant FORM_FEED : std_logic_vector(6 downto 0) := "0001100";  -- 0CH

    type state_type is (CLEARING, READY);
    signal state      : state_type;

    signal clear_next : integer range 0 to SCREEN - 1;    -- the next cell to clear
    signal clear_left : integer range 0 to SCREEN;        -- how many are left
    signal cursor     : integer range 0 to SCREEN - 1;    -- the cell of the cursor
    signal column     : integer range 0 to COLUMNS - 1;
    signal line       : integer range 0 to ROWS - 1;      -- line of the cursor, from the top
    signal base       : integer range 0 to SCREEN - 1;    -- first cell of the line of the cursor
    signal top        : integer range 0 to SCREEN - 1;    -- first cell of the top line

    signal printable  : boolean;
    signal code6      : std_logic_vector(5 downto 0);

    function next_cell (cell : integer) return integer is
    begin
        if cell = SCREEN - 1 then
            return 0;
        else
            return cell + 1;
        end if;
    end function next_cell;

    function next_row (first : integer) return integer is
    begin
        if first >= SCREEN - COLUMNS then
            return 0;
        else
            return first + COLUMNS;
        end if;
    end function next_row;

begin

    -- 20H to 7EH is a character ; 60H to 7EH (lower case) is shown as 40H to 5EH
    printable <= wdata(6 downto 5) /= "00" and wdata /= DEL;
    code6     <= '0' & wdata(4 downto 0) when wdata(6 downto 5) = "11" else wdata(5 downto 0);

    busy <= '1' when state = CLEARING else '0';

    -- the character RAM : clearing has priority, else the character at the cursor
    ram_we   <= '1' when state = CLEARING else
                '1' when wr = '1' and printable else
                '0';
    ram_addr <= std_logic_vector(to_unsigned(clear_next, 10)) when state = CLEARING else
                std_logic_vector(to_unsigned(cursor, 10));
    ram_data <= SPACE when state = CLEARING else code6;

    cursor_addr <= std_logic_vector(to_unsigned(cursor, 10));
    start_base  <= std_logic_vector(to_unsigned(top, 10));

    process (clock, reset_n)
        variable new_line  : boolean;
        variable next_base : integer range 0 to SCREEN - 1;
    begin
        if reset_n = '0' then
            state      <= CLEARING;                       -- the screen is cleared first
            clear_next <= 0;
            clear_left <= SCREEN;
            cursor     <= 0;
            column     <= 0;
            line       <= 0;
            base       <= 0;
            top        <= 0;

        elsif rising_edge(clock) then
            new_line := false;

           if clear_n = '0' or (wr = '1' and wdata = FORM_FEED and state = READY) then
                -- the whole screen again, the cursor goes home
                state      <= CLEARING;
                clear_next <= 0;
                clear_left <= SCREEN;
                cursor     <= 0;
                column     <= 0;
                line       <= 0;
                base       <= 0;
                top        <= 0;

             elsif state = CLEARING then
                clear_next <= next_cell(clear_next);
                clear_left <= clear_left - 1;
                if clear_left = 1 then
                    state <= READY;
                end if;

            elsif wr = '1' then
                if wdata = CR then
                    new_line := true;
                elsif printable then
                    cursor <= next_cell(cursor);          -- the character itself goes to the RAM above
                    if column = COLUMNS - 1 then
                        new_line := true;
                    else
                        column <= column + 1;
                    end if;
                end if;
            end if;

            if new_line then
                next_base := next_row(base);
                base   <= next_base;
                cursor <= next_base;
                column <= 0;
                if line < ROWS - 1 then
                    line <= line + 1;
                else
                    -- the last line : the top line goes to the bottom, cleared
                    top        <= next_row(top);
                    clear_next <= next_base;
                    clear_left <= COLUMNS;
                    state      <= CLEARING;
                end if;
            end if;
        end if;
    end process;

end architecture rtl;
