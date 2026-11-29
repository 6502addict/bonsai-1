/* console.inc : the console of Bonsai 1, for PLM8
 *
 * The console is the pair FF0 (status) and FF1 (data).  The hardware gives the
 * first source that has a character, the keyboard or the serial line, so a
 * program does not know which one it reads.  What is written goes to the serial
 * line and to the screen.
 *
 *   status  bit 0 : a character is waiting      bit 1 : ready to send
 *
 * Use it with  $INCLUDE ('console.inc')  and  plm8 -I sw/plm .  Only the
 * procedures that are called are generated.
 *
 *   console$init                 reset of the 6850 (the serial line only ; the
 *                                monitor does it already, a program need not)
 *   key$ready  BYTE              1 when a character is waiting, else 0
 *   get$char   BYTE              wait for a character (7 bits, as it comes)
 *   get$upper  BYTE              the same, a to z become A to Z
 *   get$line (buf, max)  BYTE    read a line into buf, give its length (see below)
 *   put$char (ch)                send a character
 *   put$crlf                     CR LF
 *   put$string (s)               send the bytes from address s up to the 0 (not sent)
 *   put$hex (v)                  2 hexadecimal digits of a byte
 *   put$hex16 (w)                4 hexadecimal digits of an address
 *   put$dec (w)                  an address in decimal, 0 to 65535, no leading zero
 *
 * get$line echoes what is typed.  BS (08H) and DEL (7FH) erase the last character,
 * ESC (1BH) cancels the line, CR (0DH) ends it.  The line is stored in buf ended
 * by a 0 : buf must hold max + 1 bytes.  A character is refused (and a BEL is sent)
 * when the line holds max characters already. */

DECLARE console$status BYTE AT (0FF0H);
DECLARE console$data   BYTE AT (0FF1H);

console$init: PROCEDURE;
    console$status = 3;                    /* master reset of the 6850 */
    console$status = 15H;                  /* divide by 16, 8 bits, no parity, 1 stop */
END console$init;

key$ready: PROCEDURE BYTE;
    RETURN console$status AND 1;
END key$ready;

get$char: PROCEDURE BYTE;
    DO WHILE (console$status AND 1) = 0;
    END;
    RETURN console$data AND 7FH;
END get$char;

get$upper: PROCEDURE BYTE;
    DECLARE c BYTE;
    c = get$char;
    IF c >= 'a' THEN
        IF c <= 'z' THEN
            c = c AND 5FH;
    RETURN c;
END get$upper;

put$char: PROCEDURE (ch);
    DECLARE ch BYTE;
    DO WHILE (console$status AND 2) = 0;
    END;
    console$data = ch;
END put$char;

put$crlf: PROCEDURE;
    CALL put$char(0DH);
    CALL put$char(0AH);
END put$crlf;

put$string: PROCEDURE (s);
    DECLARE s ADDRESS;
    DECLARE c BASED s BYTE;
    DO WHILE c <> 0;
        CALL put$char(c);
        s = s + 1;
    END;
END put$string;

put$nibble: PROCEDURE (n);
    DECLARE n BYTE;
    n = n AND 0FH;
    IF n < 10 THEN
        CALL put$char(n + '0');
    ELSE
        CALL put$char(n + 37H);
END put$nibble;

put$hex: PROCEDURE (v);
    DECLARE v BYTE;
    CALL put$nibble(SHR(v, 4));
    CALL put$nibble(v);
END put$hex;

put$hex16: PROCEDURE (w);
    DECLARE w ADDRESS;
    CALL put$hex(HIGH(w));
    CALL put$hex(LOW(w));
END put$hex16;

put$dec8: PROCEDURE (v);                   /* a byte in decimal, 0 to 255, no leading zero */
    DECLARE v BYTE;
    DECLARE (d, shown) BYTE;

    shown = 0;
    d = 0;
    DO WHILE v >= 100;
        v = v - 100;
        d = d + 1;
    END;
    IF d <> 0 THEN
        DO;
        CALL put$char(d + '0');
        shown = 1;
        END;
    d = 0;
    DO WHILE v >= 10;
        v = v - 10;
        d = d + 1;
    END;
    IF (d OR shown) <> 0 THEN
        CALL put$char(d + '0');
    CALL put$char(v + '0');
END put$dec8;


put$dec: PROCEDURE (w);
    DECLARE w ADDRESS;
    DECLARE (div, q) ADDRESS;
    DECLARE started BYTE;
    DECLARE d BYTE;
    DECLARE k BYTE;
    started = 0;
    div = 10000;
    DO k = 1 TO 5;
        q = w / div;                       /* the digit, 0 to 9 */
        d = LOW(q);
        w = w - q * div;
        IF d <> 0 THEN
            started = 1;
        IF started OR (k = 5) THEN
            CALL put$char(d + '0');
        div = div / 10;
    END;
END put$dec;

get$line: PROCEDURE (buf, max) BYTE;
    DECLARE buf ADDRESS;
    DECLARE max BYTE;
    DECLARE b BASED buf BYTE;
    DECLARE (n, c) BYTE;
    DECLARE p ADDRESS;
    DECLARE pb BASED p BYTE;
    n = 0;
    DO WHILE 1;
        c = get$char;
        IF c = 0DH THEN
            DO;
            p = buf + n;
            pb = 0;
            RETURN n;
            END;
        ELSE IF c = 1BH THEN
            DO;
            n = 0;
            CALL put$char('\');
            CALL put$crlf;
            END;
        ELSE IF (c = 8) OR (c = 7FH) THEN
            DO;
            IF n <> 0 THEN
                DO;
                n = n - 1;
                CALL put$char(8);
                CALL put$char(' ');
                CALL put$char(8);
                END;
            END;
        ELSE IF c >= ' ' THEN
            DO;
            IF n < max THEN
                DO;
                p = buf + n;
                pb = c;
                n = n + 1;
                CALL put$char(c);
                END;
            ELSE
                CALL put$char(7);
            END;
    END;
    RETURN n;
END get$line;
