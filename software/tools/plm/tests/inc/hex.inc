/* hex.inc : hexadecimal output, includes uart.inc itself (it must be read once only) */
$INCLUDE ('uart.inc')

put$nibble: PROCEDURE (n);
    DECLARE n BYTE;
    n = n AND 0FH;
    IF n < 10 THEN
        CALL put$char(n + '0');
    ELSE
        CALL put$char(n + 37H);
END put$nibble;

put$byte: PROCEDURE (v);
    DECLARE v BYTE;
    CALL put$nibble(SHR(v, 4));
    CALL put$nibble(v);
    CALL put$char(0AH);
END put$byte;

put$word: PROCEDURE (w);
    DECLARE w ADDRESS;
    CALL put$nibble(SHR(w, 12));
    CALL put$nibble(SHR(w, 8));
    CALL put$nibble(SHR(w, 4));
    CALL put$nibble(w);
    CALL put$char(0AH);
END put$word;
