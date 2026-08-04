//******************************************************************************
// ext_FRAM - CY15B104Q / CY15B108QI / CY15B116QSN SPI F-RAM shell for MSP430FR5994
//
// Define exactly one of the three chip macros below:
//   CHIP_104Q   -- CY15B104Q   (4-Mbit,  512K x 8)
//   CHIP_108QI  -- CY15B108QI  (8-Mbit, 1024K x 8)
//   CHIP_116QSN -- CY15B116QSN (16-Mbit, 2048K x 8)
//
// Connections:
//   P6.3  -> FRAM CS
//   P6.2  -> FRAM SCK  (eUSCI_A3 CLK)
//   P6.0  -> FRAM SI   (eUSCI_A3 SIMO/MOSI)
//   P6.1  <- FRAM SO   (eUSCI_A3 SOMI/MISO)
//   P2.0  <- host TX   (eUSCI_A0 RXD, LaunchPad backchannel UART)
//   P2.1  -> host RX   (eUSCI_A0 TXD, LaunchPad backchannel UART)
//
// MSP430FR5994 VCC = 3.3V -- no level shifting required.
// MCLK = SMCLK = 8 MHz (DCO); SPI = 1 MHz; UART = 115200 baud
//
// Shell address / data format:
//   All numeric arguments are plain hexadecimal -- no "0x" prefix, no spaces
//   within a number, one or more spaces between arguments.
//   Examples:  R 1A2B3C      W 07FFFF AA      n 01 02 03 04 05 06 07 08
//
//   <addr>   -- 3-byte main memory address (up to 6 hex digits)
//                104Q:   000000 - 07FFFF  (19-bit, 512 KB)
//                108QI:  000000 - 0FFFFF  (20-bit,   1 MB)
//                116QSN: 000000 - 1FFFFF  (21-bit,   2 MB)
//   <addr3>  -- 3-byte register address for WRAR/RDAR (116QSN only)
//                Volatile:     070000 - 0700FF  (see datasheet Table 38)
//                Non-volatile: 000000 - 0000FF
//   <ss>     -- special-sector byte address (2 hex digits)
//                108QI:  00 - 7F  (128 bytes)
//                116QSN: 00 - FF  (256 bytes)
//   <data>   -- 1-byte value (2 hex digits, e.g. A5)
//   <b0..b7> -- eight space-separated data bytes for WRSN
//
// Shell commands:
//   I                       RDID  -- 9-byte device ID
//   S                       RDSR  -- status register 1
//   E                       WREN  -- set write enable latch
//   D                       WRDI  -- clear write enable latch
//   R <addr>                READ  -- read byte at <addr>
//   F <addr>                FSTRD -- fast read byte at <addr>
//   W <addr> <data>         WRITE -- write <data> to <addr>
//   T <data>                WRSR  -- write status register 1
//   Z                       SLEEP/HBN/DPD (0xB9)
//   [108QI only]
//   P                       DPD   -- deep power-down (0xBA)
//   U                       RUID  -- 8-byte unique ID
//   N                       RDSN  -- 8-byte serial number
//   n <b0..b7>              WRSN  -- write 8-byte serial number
//   r <ss>                  SSRD  -- special sector read  (00-7F)
//   q <ss> <data>           SSWR  -- special sector write (00-7F)
//   [116QSN only]
//   G                       RDSR2 -- status register 2
//   1                       RDCR1 -- configuration register 1
//   2                       RDCR2 -- configuration register 2
//   4                       RDCR4 -- configuration register 4
//   5                       RDCR5 -- configuration register 5
//   A <addr3> <data>        WRAR  -- write any register at <addr3>
//   a <addr3>               RDAR  -- read any register at <addr3>
//   P                       HBN   -- hibernate (0xBA)
//   X                       RST   -- software reset (RSTEN + RST)
//   U                       RUID  -- 8-byte unique ID
//   N                       RDSN  -- 8-byte serial number
//   n <b0..b7>              WRSN  -- write 8-byte serial number
//   r <ss>                  SSRD  -- special sector read  (00-FF)
//   q <ss> <data>           SSWR  -- special sector write (00-FF)
//******************************************************************************

// Which part is attached. The build system can override this with
// --define=CHIP_xxx (see the Makefile's CHIP variable); the default below
// applies only when nothing has been selected already, which is the case for
// a plain CCS GUI build.
#if !defined(CHIP_104Q) && !defined(CHIP_108QI) && !defined(CHIP_116QSN)
#define CHIP_108QI
#endif

#include <msp430.h>
#include <stdint.h>

// Exactly one, not at least one: two chips defined at once silently builds a
// mixture of the two command sets and the wrong MAX_ADDR.
#if (defined(CHIP_104Q) + defined(CHIP_108QI) + defined(CHIP_116QSN)) != 1
#error "Define exactly one of CHIP_104Q, CHIP_108QI, or CHIP_116QSN"
#endif

// ---------- opcodes (common) ----------

#define WREN   0x06
#define WRDI   0x04
#define RDSR   0x05
#define WRSR   0x01
#define READ   0x03
#define FSTRD  0x0B
#define WRITE  0x02
#define RDID   0x9F
#define SLEEP  0xB9  // SLEEP on 104Q; HBN on 108QI; DPD on 116QSN -- same opcode

// ---------- opcodes (108QI only) ----------

#ifdef CHIP_108QI
#define SSWR   0x42
#define SSRD   0x4B
#define RUID   0x4C
#define WRSN   0xC2
#define RDSN   0xC3
#define DPD    0xBA
#endif

// ---------- opcodes (116QSN only) ----------

#ifdef CHIP_116QSN
#define RDSR2  0x07
#define RDCR1  0x35
#define RDCR2  0x3F
#define RDCR4  0x45
#define RDCR5  0x5E
#define WRAR   0x71
#define RDAR   0x65
#define SSWR   0x42
#define SSRD   0x4B
#define RUID   0x4C
#define WRSN   0xC2
#define RDSN   0xC3
#define HBN    0xBA
#define RSTEN  0x66
#define RST_   0x99  // RST_ avoids potential conflict with msp430.h macros
#endif

// ---------- address space ----------

#ifdef CHIP_116QSN
#define MAX_ADDR 0x1FFFFFul
#elif defined(CHIP_108QI)
#define MAX_ADDR 0x0FFFFFul
#else
#define MAX_ADDR 0x07FFFFul
#endif

// ---------- CS macros ----------

#define CS_LOW()   (P6OUT &= ~BIT3)
#define CS_HIGH()  (P6OUT |=  BIT3)

// ---------- globals ----------

static char buf[32];
static char line[32];

// ---------- formatting helpers (no stdio) ----------

static char hex_digit(uint8_t n)
{
    return n < 10 ? (char)('0' + n) : (char)('A' + n - 10);
}

static void fmt_byte(char *s, uint8_t b)
{
    s[0] = hex_digit(b >> 4);
    s[1] = hex_digit(b & 0xF);
}

// "0xXX\0" -- buf must be >= 5
static void fmt_byte_0x(char *s, uint8_t b)
{
    s[0] = '0'; s[1] = 'x';
    fmt_byte(s + 2, b);
    s[4] = '\0';
}

// "XX XX XX ...\0" -- buf must be >= 3*n
static void fmt_hex_bytes(char *s, const uint8_t *data, unsigned int n)
{
    unsigned int i;
    for (i = 0; i < n; i++) {
        if (i) *s++ = ' ';
        fmt_byte(s, data[i]);
        s += 2;
    }
    *s = '\0';
}

// ---------- parsing helpers (no stdio) ----------

static const char *parse_hex(const char *s, uint32_t *out)
{
    uint32_t v;
    while (*s == ' ' || *s == '\t') s++;
    if (!( (*s >= '0' && *s <= '9') ||
           (*s >= 'a' && *s <= 'f') ||
           (*s >= 'A' && *s <= 'F') ))
        return 0;
    v = 0;
    while (1) {
        if      (*s >= '0' && *s <= '9') v = (v << 4) | (uint32_t)(*s - '0');
        else if (*s >= 'a' && *s <= 'f') v = (v << 4) | (uint32_t)(*s - 'a' + 10);
        else if (*s >= 'A' && *s <= 'F') v = (v << 4) | (uint32_t)(*s - 'A' + 10);
        else break;
        s++;
    }
    *out = v;
    return s;
}

// ---------- hardware init ----------

static void clock_init(void)
{
    CSCTL0_H = CSKEY_H;
    CSCTL1   = DCOFSEL_6;
    CSCTL2   = SELA__VLOCLK | SELS__DCOCLK | SELM__DCOCLK;
    CSCTL3   = DIVA__1 | DIVS__1 | DIVM__1;
    CSCTL0_H = 0;
}

static void spi_init(void)
{
    P6OUT  |=  BIT3;
    P6DIR  |=  BIT3;
    P6SEL0 |=  BIT0 | BIT1 | BIT2;
    P6SEL1 &= ~(BIT0 | BIT1 | BIT2);

    UCA3CTLW0  = UCSWRST;
    UCA3CTLW0 |= UCMST | UCSYNC | UCMSB | UCCKPH | UCSSEL__SMCLK;
    UCA3BRW    = 8;
    UCA3CTLW0 &= ~UCSWRST;
}

static void uart_init(void)
{
    P2SEL1 |=  BIT0 | BIT1;
    P2SEL0 &= ~(BIT0 | BIT1);

    UCA0CTLW0  = UCSWRST;
    UCA0CTLW0 |= UCSSEL__SMCLK;
    UCA0BRW    = 4;
    UCA0MCTLW  = 0x5551;
    UCA0CTLW0 &= ~UCSWRST;
}

// ---------- SPI ----------

static uint8_t spi_transfer(uint8_t b)
{
    while (!(UCA3IFG & UCTXIFG));
    UCA3TXBUF = b;
    while (!(UCA3IFG & UCRXIFG));
    return UCA3RXBUF;
}

// ---------- UART ----------

static void uart_putc(char c)
{
    while (!(UCA0IFG & UCTXIFG));
    UCA0TXBUF = (uint8_t)c;
}

static void uart_puts(const char *s)
{
    while (*s) uart_putc(*s++);
}

static void uart_println(const char *s)
{
    uart_puts(s);
    uart_puts("\r\n");
}

static char uart_getc(void)
{
    while (!(UCA0IFG & UCRXIFG));
    return (char)UCA0RXBUF;
}

static int uart_getline(char *lbuf, int maxlen)
{
    int n;
    char c;
    n = 0;
    for (;;) {
        c = uart_getc();
        if (c == '\r' || c == '\n') {
            uart_puts("\r\n");
            break;
        }
        if ((c == '\b' || c == 127) && n > 0) {
            n--;
            uart_puts("\b \b");
            continue;
        }
        if (c >= ' ' && n < maxlen - 1) {
            uart_putc(c);
            lbuf[n++] = c;
        }
    }
    lbuf[n] = '\0';
    return n;
}

// ---------- common FRAM functions ----------

static char *fram_RDID(void)
{
    uint8_t id[9];
    unsigned int i;
#ifdef CHIP_108QI
    uint8_t tmp;
#endif
    CS_LOW();
    spi_transfer(RDID);
    for (i = 0; i < 9; i++) id[i] = spi_transfer(0x00);
    CS_HIGH();
#ifdef CHIP_108QI
    // 108QI sends RDID bytes LSB-first; reverse to standard JEDEC order
    for (i = 4; i-- > 0; ) { tmp = id[i]; id[i] = id[8-i]; id[8-i] = tmp; }
#endif
    fmt_hex_bytes(buf, id, 9);
    return buf;
}

static uint8_t fram_RDSR(void)
{
    uint8_t sr;
    CS_LOW();
    spi_transfer(RDSR);
    sr = spi_transfer(0x00);
    CS_HIGH();
    return sr;
}

static void fram_WREN(void)
{
    CS_LOW();
    spi_transfer(WREN);
    CS_HIGH();
}

static void fram_WRDI(void)
{
    CS_LOW();
    spi_transfer(WRDI);
    CS_HIGH();
}

static uint8_t fram_READ(uint32_t addr)
{
    uint8_t data;
    CS_LOW();
    spi_transfer(READ);
    spi_transfer((addr >> 16) & 0xFF);
    spi_transfer((addr >>  8) & 0xFF);
    spi_transfer( addr        & 0xFF);
    data = spi_transfer(0x00);
    CS_HIGH();
    return data;
}

static uint8_t fram_FSTRD(uint32_t addr)
{
    uint8_t data;
    CS_LOW();
    spi_transfer(FSTRD);
    spi_transfer((addr >> 16) & 0xFF);
    spi_transfer((addr >>  8) & 0xFF);
    spi_transfer( addr        & 0xFF);
    spi_transfer(0x00);                                // dummy byte required before data
    data = spi_transfer(0x00);
    CS_HIGH();
    return data;
}

static void fram_WRITE(uint32_t addr, uint8_t data)
{
    fram_WREN();
    CS_LOW();
    spi_transfer(WRITE);
    spi_transfer((addr >> 16) & 0xFF);
    spi_transfer((addr >>  8) & 0xFF);
    spi_transfer( addr        & 0xFF);
    spi_transfer(data);
    CS_HIGH();
}

static void fram_WRSR(uint8_t sr)
{
    fram_WREN();
    CS_LOW();
    spi_transfer(WRSR);
    spi_transfer(sr);
    CS_HIGH();
}

static void fram_SLEEP(void)
{
    CS_LOW();
    spi_transfer(SLEEP);
    CS_HIGH();
}

// ---------- 108QI-only FRAM functions ----------

#ifdef CHIP_108QI

static void fram_DPD(void)
{
    CS_LOW();
    spi_transfer(DPD);
    CS_HIGH();
}

static char *fram_RUID(void)
{
    uint8_t id[8];
    unsigned int i;
    CS_LOW();
    spi_transfer(RUID);
    for (i = 0; i < 8; i++) id[i] = spi_transfer(0x00);
    CS_HIGH();
    fmt_hex_bytes(buf, id, 8);
    return buf;
}

static char *fram_RDSN(void)
{
    uint8_t sn[8];
    unsigned int i;
    CS_LOW();
    spi_transfer(RDSN);
    for (i = 0; i < 8; i++) sn[i] = spi_transfer(0x00);
    CS_HIGH();
    fmt_hex_bytes(buf, sn, 8);
    return buf;
}

static void fram_WRSN(uint8_t *sn)
{
    unsigned int i;
    fram_WREN();
    CS_LOW();
    spi_transfer(WRSN);
    for (i = 0; i < 8; i++) spi_transfer(sn[i]);
    CS_HIGH();
}

static uint8_t fram_SSRD(uint8_t addr)
{
    uint8_t data;
    CS_LOW();
    spi_transfer(SSRD);
    spi_transfer(0x00);
    spi_transfer(0x00);
    spi_transfer(addr & 0x7F);
    data = spi_transfer(0x00);
    CS_HIGH();
    return data;
}

static void fram_SSWR(uint8_t addr, uint8_t data)
{
    fram_WREN();
    CS_LOW();
    spi_transfer(SSWR);
    spi_transfer(0x00);
    spi_transfer(0x00);
    spi_transfer(addr & 0x7F);
    spi_transfer(data);
    CS_HIGH();
}

#endif // CHIP_108QI

// ---------- 116QSN-only FRAM functions ----------

#ifdef CHIP_116QSN

static uint8_t fram_RDSR2(void)
{
    uint8_t sr2;
    CS_LOW();
    spi_transfer(RDSR2);
    sr2 = spi_transfer(0x00);
    CS_HIGH();
    return sr2;
}

static uint8_t fram_RDCR(uint8_t opcode)
{
    uint8_t cr;
    CS_LOW();
    spi_transfer(opcode);
    cr = spi_transfer(0x00);
    CS_HIGH();
    return cr;
}

static void fram_WRAR(uint32_t addr, uint8_t data)
{
    fram_WREN();
    CS_LOW();
    spi_transfer(WRAR);
    spi_transfer((addr >> 16) & 0xFF);
    spi_transfer((addr >>  8) & 0xFF);
    spi_transfer( addr        & 0xFF);
    spi_transfer(data);
    CS_HIGH();
}

static uint8_t fram_RDAR(uint32_t addr)
{
    uint8_t data;
    CS_LOW();
    spi_transfer(RDAR);
    spi_transfer((addr >> 16) & 0xFF);
    spi_transfer((addr >>  8) & 0xFF);
    spi_transfer( addr        & 0xFF);
    spi_transfer(0x00);                                // dummy byte (CR5 register latency, default 1)
    data = spi_transfer(0x00);
    CS_HIGH();
    return data;
}

static void fram_HBN(void)
{
    CS_LOW();
    spi_transfer(HBN);
    CS_HIGH();
}

static void fram_RST(void)
{
    CS_LOW(); spi_transfer(RSTEN); CS_HIGH();
    CS_LOW(); spi_transfer(RST_);  CS_HIGH();
}

static char *fram_RUID(void)
{
    uint8_t id[8];
    unsigned int i;
    CS_LOW();
    spi_transfer(RUID);
    for (i = 0; i < 8; i++) id[i] = spi_transfer(0x00);
    CS_HIGH();
    fmt_hex_bytes(buf, id, 8);
    return buf;
}

static char *fram_RDSN(void)
{
    uint8_t sn[8];
    unsigned int i;
    CS_LOW();
    spi_transfer(RDSN);
    for (i = 0; i < 8; i++) sn[i] = spi_transfer(0x00);
    CS_HIGH();
    fmt_hex_bytes(buf, sn, 8);
    return buf;
}

static void fram_WRSN(uint8_t *sn)
{
    unsigned int i;
    fram_WREN();
    CS_LOW();
    spi_transfer(WRSN);
    for (i = 0; i < 8; i++) spi_transfer(sn[i]);
    CS_HIGH();
}

static uint8_t fram_SSRD(uint8_t addr)
{
    uint8_t data;
    CS_LOW();
    spi_transfer(SSRD);
    spi_transfer(0x00);
    spi_transfer(0x00);
    spi_transfer(addr);                                // 256-byte sector: 0x00-0xFF
    data = spi_transfer(0x00);
    CS_HIGH();
    return data;
}

static void fram_SSWR(uint8_t addr, uint8_t data)
{
    fram_WREN();
    CS_LOW();
    spi_transfer(SSWR);
    spi_transfer(0x00);
    spi_transfer(0x00);
    spi_transfer(addr);                                // 256-byte sector: 0x00-0xFF
    spi_transfer(data);
    CS_HIGH();
}

#endif // CHIP_116QSN

// ---------- main ----------

int main(void)
{
    WDTCTL = WDTPW | WDTHOLD;

    clock_init();
    spi_init();
    uart_init();

    PM5CTL0 &= ~LOCKLPM5;

#ifdef CHIP_108QI
    uart_println("CY15B108QI (8-Mbit, 1024K x 8)");
#elif defined(CHIP_116QSN)
    uart_println("CY15B116QSN (16-Mbit, 2048K x 8)");
#else
    uart_println("CY15B104Q (4-Mbit, 512K x 8)");
#endif
    uart_puts("> ");

    while (1) {
        int n;
        const char *p;
        uint32_t addr, data;
#if defined(CHIP_108QI) || defined(CHIP_116QSN)
        unsigned int i;
#endif

        n = uart_getline(line, sizeof(line));
        if (n == 0) { uart_puts("> "); continue; }

        switch (line[0]) {
            case 'I':
                uart_println(fram_RDID());
                break;
            case 'S':
                fmt_byte_0x(buf, fram_RDSR());
                uart_println(buf);
                break;
            case 'E':
                fram_WREN();
                break;
            case 'D':
                fram_WRDI();
                break;
            case 'R':
                p = parse_hex(line + 1, &addr);
                if (p && addr <= MAX_ADDR) {
                    fmt_byte_0x(buf, fram_READ(addr));
                    uart_println(buf);
                } else {
                    uart_println("usage: R <addr>");
                }
                break;
            case 'F':
                p = parse_hex(line + 1, &addr);
                if (p && addr <= MAX_ADDR) {
                    fmt_byte_0x(buf, fram_FSTRD(addr));
                    uart_println(buf);
                } else {
                    uart_println("usage: F <addr>");
                }
                break;
            case 'W':
                p = parse_hex(line + 1, &addr);
                p = p ? parse_hex(p, &data) : 0;
                if (p && addr <= MAX_ADDR)
                    fram_WRITE(addr, (uint8_t)data);
                else
                    uart_println("usage: W <addr> <data>");
                break;
            case 'T':
                p = parse_hex(line + 1, &data);
                if (p)
                    fram_WRSR((uint8_t)data);
                else
                    uart_println("usage: T <data>");
                break;
            case 'Z':
                fram_SLEEP();
                break;

#ifdef CHIP_108QI
            case 'P':
                fram_DPD();
                break;
            case 'U':
                uart_println(fram_RUID());
                break;
            case 'N':
                uart_println(fram_RDSN());
                break;
            case 'n': {
                uint8_t sn[8];
                int ok;
                uint32_t b;
                ok = 1;
                p = line + 1;
                for (i = 0; i < 8; i++) {
                    p = parse_hex(p, &b);
                    if (!p) { ok = 0; break; }
                    sn[i] = (uint8_t)b;
                }
                if (ok)
                    fram_WRSN(sn);
                else
                    uart_println("usage: n <b0 b1 b2 b3 b4 b5 b6 b7>");
                break;
            }
            case 'r':
                p = parse_hex(line + 1, &addr);
                if (p && addr <= 0x7F) {
                    fmt_byte_0x(buf, fram_SSRD((uint8_t)addr));
                    uart_println(buf);
                } else {
                    uart_println("usage: r <addr> (0x00-0x7F)");
                }
                break;
            case 'q':
                p = parse_hex(line + 1, &addr);
                p = p ? parse_hex(p, &data) : 0;
                if (p && addr <= 0x7F)
                    fram_SSWR((uint8_t)addr, (uint8_t)data);
                else
                    uart_println("usage: q <addr> <data> (addr 0x00-0x7F)");
                break;
#endif // CHIP_108QI

#ifdef CHIP_116QSN
            case 'G':
                fmt_byte_0x(buf, fram_RDSR2());
                uart_println(buf);
                break;
            case '1':
                fmt_byte_0x(buf, fram_RDCR(RDCR1));
                uart_println(buf);
                break;
            case '2':
                fmt_byte_0x(buf, fram_RDCR(RDCR2));
                uart_println(buf);
                break;
            case '4':
                fmt_byte_0x(buf, fram_RDCR(RDCR4));
                uart_println(buf);
                break;
            case '5':
                fmt_byte_0x(buf, fram_RDCR(RDCR5));
                uart_println(buf);
                break;
            case 'A':
                p = parse_hex(line + 1, &addr);
                p = p ? parse_hex(p, &data) : 0;
                if (p)
                    fram_WRAR(addr, (uint8_t)data);
                else
                    uart_println("usage: A <addr3> <data>");
                break;
            case 'a':
                p = parse_hex(line + 1, &addr);
                if (p) {
                    fmt_byte_0x(buf, fram_RDAR(addr));
                    uart_println(buf);
                } else {
                    uart_println("usage: a <addr3>");
                }
                break;
            case 'P':
                fram_HBN();
                break;
            case 'X':
                fram_RST();
                break;
            case 'U':
                uart_println(fram_RUID());
                break;
            case 'N':
                uart_println(fram_RDSN());
                break;
            case 'n': {
                uint8_t sn[8];
                int ok;
                uint32_t b;
                ok = 1;
                p = line + 1;
                for (i = 0; i < 8; i++) {
                    p = parse_hex(p, &b);
                    if (!p) { ok = 0; break; }
                    sn[i] = (uint8_t)b;
                }
                if (ok)
                    fram_WRSN(sn);
                else
                    uart_println("usage: n <b0 b1 b2 b3 b4 b5 b6 b7>");
                break;
            }
            case 'r':
                p = parse_hex(line + 1, &addr);
                if (p && addr <= 0xFF) {
                    fmt_byte_0x(buf, fram_SSRD((uint8_t)addr));
                    uart_println(buf);
                } else {
                    uart_println("usage: r <addr> (0x00-0xFF)");
                }
                break;
            case 'q':
                p = parse_hex(line + 1, &addr);
                p = p ? parse_hex(p, &data) : 0;
                if (p && addr <= 0xFF)
                    fram_SSWR((uint8_t)addr, (uint8_t)data);
                else
                    uart_println("usage: q <addr> <data> (addr 0x00-0xFF)");
                break;
#endif // CHIP_116QSN

            default:
                uart_println("?");
                break;
        }

        uart_puts("> ");
    }
}
