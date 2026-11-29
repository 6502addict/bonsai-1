/* uart.inc : the console on the UART (test library) */
DECLARE uart$status BYTE AT (0FF0H);
DECLARE uart$data   BYTE AT (0FF1H);

put$char: PROCEDURE (ch);
    DECLARE ch BYTE;
    DO WHILE (uart$status AND 2) = 0;
    END;
    uart$data = ch;
END put$char;

put$crlf: PROCEDURE;                       /* never called : must not be generated */
    CALL put$char(0DH);
    CALL put$char(0AH);
END put$crlf;
