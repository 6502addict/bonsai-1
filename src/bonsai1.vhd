--------------------------------------------------------------------------------
--  bonsai1.vhd: CPU8 + 4 KB RAM +  UART + LPT, Tang Nano 1K
--
--  Board : Tang Nano 1K (GW1NZ-1), 27 MHz crystal
--  Pins  : sys_clk, sys_rst_n (active low), serial_in, serial_out, lpt_out, led(2:0)
--
--  Memory map (12-bit CPU address):
--      000-FEF   RAM (through the DAT, see below)
--      FF0       UART status / control          (MC6850 style)
--      FF1       UART data
--      FF2       LPT  status
--      FF3       LPT  data
--      FF4       KBD  status
--      FF5       KBD  data
--      FF6       SCREEN status  (bit 7 = busy)
--      FF7       SCREEN data    (7 bit ASCII, write only)
--      FF8-FFF   free for new peripherals
--
--  The modules:
--      cpu8_ram     8 KB block RAM, initial content from rom_pkg.vhd
--      mc6850_uart  serial port
--      iface_lpt    serial printer port
--      video_screen terminal
--      kbd_receiver usb keyboard from pico
--
--  DAT (like the MP-09B): the CPU address is a logical page (A11..A8, 16 pages
--  of 256 bytes) plus an offset. A 16 x 5 bit table gives the physical page
--  among 32 (the 8 KB of RAM). After a reset the table is the identity (page n
--  -> page n), so 4 KB programs run unchanged. FF0-FF7 are decoded on the
--  logical address and are always visible. The reset restores the table, it
--  does not clear the RAM.
--
--  Reset: the CPU is held in reset for 64 more clocks after the button is
--  released, so the divided serial clock has already run when it starts.
--
--  The CPU does one bus cycle every two clock edges ('ce' toggles): the block
--  RAM is synchronous, the address is presented at the first edge and the data
--  is read at the second one.
--
--  LED: red = CPU halted (HLT). The LEDs are active low.
--------------------------------------------------------------------------------
library ieee;
    use ieee.std_logic_1164.all;
    use ieee.numeric_std.all;

entity bonsai1 is
    port (
        sys_clk     : in    std_logic;                      -- 27 MHz crystal
        sys_rst_n   : in    std_logic;                      -- reset button, active low
        led         : out   std_logic_vector(2 downto 0);
        serial_in   : in    std_logic;
        serial_out  : out   std_logic;
        lpt_out     : out   std_logic;
        kbd_in      : in    std_logic;
        video_sync  : out   std_logic;                      -- composite sync, 1 resistor
        video_luma  : out   std_logic;                      -- video dots, 1 resistor
        btn_n       : in    std_logic 
    );
end entity bonsai1;

architecture rtl of bonsai1 is

    ----------------------------------------------------------------------------
    --  Components
    ----------------------------------------------------------------------------
    component cpu8 is
      port (
        clk      : in  std_logic;
        rst      : in  std_logic;                       -- reset, actif haut
        ce       : in  std_logic := '1';                -- validation de cycle
        addr     : out std_logic_vector(11 downto 0);
        data_in  : in  std_logic_vector(7 downto 0);
        data_out : out std_logic_vector(7 downto 0);
        rw       : out std_logic;                       -- '1' lecture, '0' ecriture
        vma      : out std_logic;                       -- toujours '1'
        dbg_pc   : out std_logic_vector(11 downto 0);
        dbg_a    : out std_logic_vector(7 downto 0);
        dbg_c    : out std_logic;
        dbg_f0   : out std_logic;                       -- '1' : debut d'instruction
        dbg_halt : out std_logic                        -- '1' : CPU arrete (HLT)
      );
    end component;

    component clock_divider is
        generic (divider : integer := 4);
        port (
            reset_n  : in  std_logic := '1';
            clk_in   : in  std_logic;
            clk_out  : out std_logic
        );
    end component;

    component cpu8_ram is
        generic (
            ADDR_BITS  : positive := 13;    -- 13 address bits = 8 KB
            INIT_BYTES : integer  := 4096   -- number of bytes preloaded from ROM_INIT
        );
        port (
            clock    : in  std_logic;
            cs_n     : in  std_logic;       -- chip select, active low
            we_n     : in  std_logic;       -- write enable, active low
            address  : in  std_logic_vector(ADDR_BITS - 1 downto 0);
            data_in  : in  std_logic_vector(7 downto 0);
            data_out : out std_logic_vector(7 downto 0)
        );
    end component;

    component mc6850_uart is
        port (
            phi2        : in  std_logic;
            serial_clk  : in  std_logic;                   -- 16x baud clock
            reset_n     : in  std_logic;
            cs_n        : in  std_logic;
            rw          : in  std_logic;
            address     : in  std_logic;
            data_in     : in  std_logic_vector(7 downto 0);
            data_out    : out std_logic_vector(7 downto 0);
            irq_n       : out std_logic;
            rx          : in  std_logic;
            tx          : out std_logic
        );
    end component;

    component lpt_iface is
        port (
            clock      : in  std_logic;
            reset      : in  std_logic;                     -- active high
            serial_clk : in  std_logic;                     -- x16 baud clock
            format     : in  std_logic_vector(2 downto 0);  -- MC6850 CR4:CR3:CR2
            ce         : in  std_logic;                     -- bus cycle strobe
            cs_n       : in  std_logic;
            rs         : in  std_logic;                     -- 0 = status, 1 = data
            rw         : in  std_logic;                     -- '1' = read
            data_in    : in  std_logic_vector(7 downto 0);
            data_out   : out std_logic_vector(7 downto 0);

            tx         : out std_logic
        );
    end component;

    component video_screen is
        generic (PAL : boolean := true);
        port (
            clock   : in  std_logic;
            reset_n : in  std_logic;
            clear_n : in  std_logic;
            wr      : in  std_logic;
            wdata   : in  std_logic_vector(6 downto 0);
            busy    : out std_logic;
            sync    : out std_logic;
            video   : out std_logic
        );
    end component;

    component kbd_receiver is
        port (
            clock      : in  std_logic;
            kbd_clk    : in  std_logic;   -- x16 baud clock
            reset_n    : in  std_logic;
            cs_n       : in  std_logic;
            rw         : in  std_logic;
            address    : in  std_logic;
            data_out   : out std_logic_vector(7 downto 0);
            key_ready  : out std_logic;
            rx         : in  std_logic
        );
    end component;

    component button_pulse is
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
    end component;


    ----------------------------------------------------------------------------
    --  Constants
    ----------------------------------------------------------------------------
    constant UARTBAUD       : integer := 115200;
    constant LPTBAUD        : integer := 19200;
    constant KBDBAUD        : integer := 9600;
    constant CLK_HZ         : integer := 27_000_000;               -- PLL output
    constant SCREEN_PAL     : boolean := false;                    -- false : NTSC
    constant MIRROR_UART    : boolean := true;                     -- what is written to FF1 also goes to the screen

    ----------------------------------------------------------------------------
    --  Clock and reset
    ----------------------------------------------------------------------------
    signal cpu_clk          : std_logic;
    signal low_reset_n      : std_logic;
    signal low_reset        : std_logic;                      -- same, active high
    signal cpu_reset_n      : std_logic;
    signal rst              : std_logic;                      -- CPU reset, active high
    signal start_count      : unsigned(6 downto 0) := (others => '0');
    signal serial_clk       : std_logic;
    signal lpt_clk          : std_logic;
    signal kbd_clk          : std_logic;

    ----------------------------------------------------------------------------
    --  CPU bus
    ----------------------------------------------------------------------------
    signal ce               : std_logic := '0';
    signal addr             : std_logic_vector(11 downto 0);
    signal din              : std_logic_vector(7 downto 0);
    signal dout             : std_logic_vector(7 downto 0);
    signal rw               : std_logic;
    signal vma              : std_logic;
    signal halted           : std_logic;

    ----------------------------------------------------------------------------
    --  Address decoding
    ----------------------------------------------------------------------------
    signal sel_uart_status   : std_logic;                      -- FF0  UART   status
    signal sel_uart_data     : std_logic;                      -- FF1  UART   data
    signal sel_lpt_status    : std_logic;                      -- FF2  LPT    status
    signal sel_lpt_data      : std_logic;                      -- FF3  LPT    data
    signal sel_kbd_status    : std_logic;                      -- FF2  KBD    status
    signal sel_kbd_data      : std_logic;                      -- FF3  KBD    data
    signal sel_screen_status : std_logic;                      -- FF6  SCREEN status
    signal sel_screen_data   : std_logic;                      -- FF7  SCREEN data
    signal sel_io            : std_logic;                      -- any of the above

    signal uart_cs_n         : std_logic;
    signal lpt_cs_n          : std_logic;
    signal kbd_cs_n          : std_logic;
    signal ram_cs_n          : std_logic;
    signal screen_cs_n       : std_logic;
    signal ram_we_n          : std_logic;

    ----------------------------------------------------------------------------
    --  Data from each peripheral
    ----------------------------------------------------------------------------
    signal uart_d            : std_logic_vector(7 downto 0);
    signal ram_d             : std_logic_vector(7 downto 0);
    signal lpt_d             : std_logic_vector(7 downto 0);
    signal kbd_d             : std_logic_vector(7 downto 0);
    signal screen_d          : std_logic_vector(7 downto 0);

    -- serial input, through 2 flip-flops
    signal rx_m              : std_logic;
    signal rx_s              : std_logic;
    -- kbd input, through 2 flip-flops
    signal kbd_m              : std_logic;
    signal kbd_s              : std_logic;

    signal screen_wr         : std_logic;
    signal screen_busy       : std_logic;
    signal key_ready         : std_logic;                      -- from kbd_receiver
    signal src_kbd           : std_logic := '0';               -- source frozen during a FF1 access
    signal console_kbd       : std_logic;                      -- this FF1 read is served by the keyboard
    signal status_d          : std_logic_vector(7 downto 0);   -- merged FF0
    signal clear_n           : std_logic;

begin

    ----------------------------------------------------------------------------
    --  Reset, in two steps (see the header)
    ----------------------------------------------------------------------------
    low_reset_n <= sys_rst_n;
    low_reset   <= not low_reset_n;

    ----------------------------------------------------------------------------
    --  Clock, no we run directly on sys_clk to spare the pll
    ----------------------------------------------------------------------------
    cpu_clk     <= sys_clk;

    -- Keep the CPU in reset for 64 more clocks, long enough for the clock
    -- divider to have produced one full serial clock cycle
    process (cpu_clk)
    begin
        if rising_edge(cpu_clk) then
            if low_reset_n = '0' then
                start_count <= (others => '0');
            elsif start_count(6) = '0' then
                start_count <= start_count + 1;
            end if;
        end if;
    end process;

    cpu_reset_n <= low_reset_n and start_count(6);
    rst         <= not cpu_reset_n;

    ----------------------------------------------------------------------------
    --  Bus cycle: one every two clock edges
    ----------------------------------------------------------------------------
    process (cpu_clk)
    begin
        if rising_edge(cpu_clk) then
            if rst = '1' then
                ce <= '0';
            else
                ce <= not ce;
            end if;
        end if;
    end process;

    ----------------------------------------------------------------------------
    --  CPU
    ----------------------------------------------------------------------------
    cpu : cpu8                           port map (clk        => cpu_clk, 
                                                   rst        => rst, 
                                                   ce         => ce,
                                                   addr       => addr, 
                                                   data_in    => din, 
                                                   data_out   => dout,
                                                   rw         => rw, 
                                                   vma        => vma,
                                                   dbg_pc     => open, 
                                                   dbg_a      => open, 
                                                   dbg_c      => open, 
                                                   dbg_f0     => open,
                                                   dbg_halt   => halted);


    ----------------------------------------------------------------------------
    --  Address decoding. The I/O registers are decoded on the logical address,
    --  so they stay visible whatever the DAT says.
    ----------------------------------------------------------------------------
    sel_uart_status   <= '1' when addr = x"FF0" else '0';
    sel_uart_data     <= '1' when addr = x"FF1" else '0';
    sel_lpt_status    <= '1' when addr = x"FF2" else '0';
    sel_lpt_data      <= '1' when addr = x"FF3" else '0';
    sel_kbd_status    <= '1' when addr = x"FF4" else '0';
    sel_kbd_data      <= '1' when addr = x"FF5" else '0';
    sel_screen_status <= '1' when addr = x"FF6" else '0';
    sel_screen_data   <= '1' when addr = x"FF7" else '0';
    sel_io            <= sel_uart_status or sel_uart_data or sel_lpt_status or sel_lpt_data or sel_kbd_status or sel_kbd_data or sel_screen_status or sel_screen_data;

    -- Console input: the keyboard comes first, the serial port otherwise.
    -- src_kbd follows key_ready, but is frozen during an access to FF1,
    -- because the read itself clears key_ready on the first clock.
    process (cpu_clk)
    begin
        if rising_edge(cpu_clk) then
            if sel_uart_data = '0' then
                src_kbd <= key_ready;
            end if;
        end if;
    end process;

    console_kbd  <= '1' when sel_uart_data = '1' and rw = '1' and src_kbd = '1' else '0';

    uart_cs_n    <= not ((sel_uart_status   or sel_uart_data) and not console_kbd);
    lpt_cs_n     <= not (sel_lpt_status     or sel_lpt_data);
    screen_cs_n  <= not (sel_screen_status  or sel_screen_data);
    kbd_cs_n     <= not (sel_kbd_status     or sel_kbd_data or console_kbd);

    ----------------------------------------------------------------------------
    --  RAM: selected when the address is not an I/O register
    ----------------------------------------------------------------------------
    ram_cs_n <= sel_io;

    -- Write only on the bus-cycle edge (ce = '1') and when the CPU writes
    ram_we_n <= '0' when (ce = '1' and rw = '0') else '1';

    ram : cpu8_ram                    generic map (ADDR_BITS  => 12,
                                                   INIT_BYTES => 4096)
                                         port map (clock      => cpu_clk,
                                                   cs_n       => ram_cs_n,
                                                   we_n       => ram_we_n,
                                                   address    => addr,
                                                   data_in    => dout,
                                                   data_out   => ram_d);

    ----------------------------------------------------------------------------
    --  Serial port
    ----------------------------------------------------------------------------
    process (cpu_clk)
    begin
        if rising_edge(cpu_clk) then
            rx_m <= serial_in;
            rx_s <= rx_m;
        end if;
    end process;

    div : clock_divider               generic map (divider    => (CLK_HZ + 8 * UARTBAUD) / (UARTBAUD * 16))
                                         port map (reset_n    => low_reset_n,
                                                   clk_in     => cpu_clk,
                                                   clk_out    => serial_clk);

    acia : mc6850_uart                   port map (phi2       => cpu_clk,
                                                   serial_clk => serial_clk,
                                                   reset_n    => low_reset_n,
                                                   cs_n       => uart_cs_n,
                                                   rw         => rw,
                                                   address    => addr(0),
                                                   data_in    => dout,
                                                   data_out   => uart_d,
                                                   irq_n      => open,
                                                   rx         => rx_s,
                                                   tx         => serial_out);

    ----------------------------------------------------------------------------
    --  Printer port
    ----------------------------------------------------------------------------

    lck : clock_divider               generic map (divider    => (CLK_HZ + 8 * LPTBAUD) / (LPTBAUD * 16))
                                         port map (reset_n    => low_reset_n,
                                                   clk_in     => cpu_clk,
                                                   clk_out    => lpt_clk);

    lpt : lpt_iface                      port map (clock      => cpu_clk,
                                                   reset      => rst,                 -- active high
                                                   serial_clk => lpt_clk,
                                                   format     => "101",               -- 8N1, same as the terminal
                                                   ce         => ce,
                                                   cs_n       => lpt_cs_n,
                                                   rs         => addr(0),             -- 0 = status, 1 = data
                                                   rw         => rw,
                                                   data_in    => dout,
                                                   data_out   => lpt_d,
                                                   tx         => lpt_out);

    ----------------------------------------------------------------------------
    --  Keyboard port
    ----------------------------------------------------------------------------
    process (cpu_clk)
    begin
        if rising_edge(cpu_clk) then
            kbd_m <= kbd_in;
            kbd_s <= kbd_m;
        end if;
    end process;

    kck : clock_divider               generic map (divider    => (CLK_HZ + 8 * KBDBAUD) / (KBDBAUD * 16))
                                         port map (reset_n    => low_reset_n,
                                                   clk_in     => cpu_clk,
                                                   clk_out    => kbd_clk);

    kbd : kbd_receiver                   port map (clock      => cpu_clk,
                                                   kbd_clk    => kbd_clk,
                                                   reset_n    => low_reset_n,
                                                   cs_n       => kbd_cs_n,
                                                   rw         => rw,
                                                   address    => addr(0),
                                                   data_out   => kbd_d,
                                                   key_ready  => key_ready,
                                                   rx         => kbd_s);

    ----------------------------------------------------------------------------
    --  Screen : one clock pulse on the bus-cycle edge of a write to FF7
    --  (with MIRROR_UART, also of a write to FF1, the UART data : the monitor
    --  then shows on the screen what it sends to the terminal)
    ----------------------------------------------------------------------------
    
    dbn : button_pulse                   port map (clock      => sys_clk,
                                                   reset_n    => low_reset_n,
                                                   button_n   => btn_n,
                                                   pulse_n    => clear_n);

    screen_wr <= '1' when ce = '1' and rw = '0' and
                          (sel_screen_data = '1' or (MIRROR_UART and sel_uart_data = '1'))
                 else '0';

    screen : video_screen             generic map (PAL        => SCREEN_PAL)
                                         port map (clock      => cpu_clk,
                                                   reset_n    => low_reset_n,
                                                   clear_n    => clear_n,
                                                   wr         => screen_wr,
                                                   wdata      => dout(6 downto 0),
                                                   busy       => screen_busy,
                                                   sync       => video_sync,
                                                   video      => video_luma);

    screen_d <= screen_busy & "0000000";

    ----------------------------------------------------------------------------
    --  What the CPU reads
    ----------------------------------------------------------------------------
    status_d <= uart_d(7 downto 1) & (uart_d(0) or key_ready);

    din <= status_d  when sel_uart_status = '1' else
           kbd_d     when console_kbd     = '1' else   
           uart_d    when uart_cs_n       = '0' else
           lpt_d     when lpt_cs_n        = '0' else
           screen_d  when screen_cs_n     = '0' else
           kbd_d     when kbd_cs_n        = '0' else
           ram_d;


    led <= "110" when halted = '1' else "111";

end architecture rtl;