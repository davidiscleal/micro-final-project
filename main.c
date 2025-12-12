#include <stdint.h>
#include "tm4c123gh6pm.h"

// =====================================================
// SysTick delays (for LCD 8-bit driver)
// =====================================================
void SysTick_Wait(uint32_t ticks) {
    NVIC_ST_RELOAD_R = ticks - 1;
    NVIC_ST_CURRENT_R = 0;
    while((NVIC_ST_CTRL_R & 0x00010000) == 0) {
        // wait for COUNT flag
    }
}

void SysTick_Wait1ms(uint32_t ms) {
    for(uint32_t i = 0; i < ms; i++) {
        SysTick_Wait(16000000U / 1000U);  // 1 ms at 16 MHz
    }
}

void SysTick_Init(void) {
    NVIC_ST_CTRL_R = 0;                 // disable
    NVIC_ST_RELOAD_R = 0x00FFFFFF;      // max reload
    NVIC_ST_CURRENT_R = 0;              // clear current
    NVIC_ST_CTRL_R = 0x00000005;        // enable, core clock, no interrupt
}

static void DelayMs(uint32_t ms) { SysTick_Wait1ms(ms); }

// =====================================================
// UART0 DEBUG (PuTTY) – 9600 baud, 8-N-1, PIOSC 16 MHz
// =====================================================
void UART0_Init(void){
    SYSCTL_RCGCUART_R |= 0x01;   // UART0 clock
    SYSCTL_RCGCGPIO_R |= 0x01;   // Port A clock
    while((SYSCTL_PRGPIO_R & 0x01) == 0){}  // wait for Port A ready

    UART0_CTL_R = 0;             // disable UART0
    UART0_CC_R  = 0x5;           // PIOSC 16 MHz

    // 9600 baud @ 16 MHz
    UART0_IBRD_R = 104;
    UART0_FBRD_R = 11;
    UART0_LCRH_R = 0x60;         // 8-bit, no parity, 1 stop
    UART0_CTL_R  = 0x301;        // enable UART0, TXE, RXE

    // PA0, PA1 as UART
    GPIO_PORTA_AFSEL_R |= 0x03;  // PA0-1 alt function
    GPIO_PORTA_DEN_R   |= 0x03;  // digital enable
    GPIO_PORTA_PCTL_R   = (GPIO_PORTA_PCTL_R & 0xFFFFFF00) | 0x00000011;
    GPIO_PORTA_AMSEL_R &= ~0x03; // no analog
}

void UART0_OutChar(char data){
    while(UART0_FR_R & 0x20){}   // wait while TXFF
    UART0_DR_R = data;
}

void UART0_OutString(const char *pt){
    while(*pt){
        UART0_OutChar(*pt++);
    }
}

// =====================================================
// UART1 FROM ESP32 – PB0 = U1RX, 9600 baud, PIOSC 16 MHz
// =====================================================
void UART1_Init(void){
    SYSCTL_RCGCUART_R |= (1U << 1);   // UART1 clock
    SYSCTL_RCGCGPIO_R |= (1U << 1);   // Port B clock
    while((SYSCTL_PRGPIO_R & (1U << 1)) == 0){} // wait for Port B

    UART1_CTL_R &= ~0x01;             // disable UART1
    UART1_CC_R   = 0x5;               // PIOSC 16 MHz

    UART1_IBRD_R = 104;               // 9600 baud
    UART1_FBRD_R = 11;
    UART1_LCRH_R = (0x3 << 5);        // 8-bit, FEN=0

    UART1_CTL_R = (1U << 9) | (1U << 0);   // RXE + UARTEN

    // PB0 as U1RX only (leave PB4–PB7 alone for LCD D4–D7)
    GPIO_PORTB_AFSEL_R |=  (1U << 0);
    GPIO_PORTB_DEN_R   |=  (1U << 0);
    GPIO_PORTB_AMSEL_R &= ~(1U << 0);

    GPIO_PORTB_PCTL_R &= ~(0xFu << (0 * 4));
    GPIO_PORTB_PCTL_R |=  (0x1u << (0 * 4));
}

static inline int UART1_RxAvailable(void){
    return (UART1_FR_R & 0x10) == 0;  // RXFE clear -> data present
}

char UART1_InChar(void){
    while(UART1_FR_R & 0x10){}   // wait while RXFE
    return (char)(UART1_DR_R & 0xFF);
}

// =====================================================
// SIMPLE LOOP DELAYS (used by keypad)
// =====================================================
void delayUs(int n){
    volatile int i, j;
    for(i = 0; i < n; i++){
        for(j = 0; j < 3; j++){}
    }
}

void delayMs(int n){
    volatile int i, j;
    for(i = 0; i < n; i++){
        for(j = 0; j < 3180; j++){}
    }
}

// =====================================================
// LCD – 8-bit DRIVER WITH YOUR WIRING
// RS = PA5, E = PA6, R/W = GND
// D0–D3 = PE1–PE4, D4–D7 = PB4–PB7
// =====================================================
#define LCD_RS        0x20   // PA5
#define LCD_E         0x40   // PA6
#define LCD_PE_DMASK  0x1E   // PE1–PE4 -> D0–D3
#define LCD_PB_DMASK  0xF0   // PB4–PB7 -> D4–D7

static void LCD_PulseEnable(void){
    GPIO_PORTA_DATA_R |= LCD_E;
    DelayMs(1);
    GPIO_PORTA_DATA_R &= ~LCD_E;
    DelayMs(1);
}

static void LCD_Write8(uint8_t data){
    GPIO_PORTE_DATA_R &= ~LCD_PE_DMASK;
    GPIO_PORTB_DATA_R &= ~LCD_PB_DMASK;

    // D0–D3 -> PE1–PE4
    if (data & (1 << 0)) GPIO_PORTE_DATA_R |= (1 << 1);
    if (data & (1 << 1)) GPIO_PORTE_DATA_R |= (1 << 2);
    if (data & (1 << 2)) GPIO_PORTE_DATA_R |= (1 << 3);
    if (data & (1 << 3)) GPIO_PORTE_DATA_R |= (1 << 4);

    // D4–D7 -> PB4–PB7
    if (data & (1 << 4)) GPIO_PORTB_DATA_R |= (1 << 4);
    if (data & (1 << 5)) GPIO_PORTB_DATA_R |= (1 << 5);
    if (data & (1 << 6)) GPIO_PORTB_DATA_R |= (1 << 6);
    if (data & (1 << 7)) GPIO_PORTB_DATA_R |= (1 << 7);
}

void LCD_Command(uint8_t cmd){
    GPIO_PORTA_DATA_R &= ~LCD_RS;   // RS = 0
    LCD_Write8(cmd);
    LCD_PulseEnable();
    DelayMs(5);
}

void LCD_Data(uint8_t data){
    GPIO_PORTA_DATA_R |= LCD_RS;    // RS = 1
    LCD_Write8(data);
    LCD_PulseEnable();
    DelayMs(2);
}

void LCD_Clear(void){
    LCD_Command(0x01);
    DelayMs(5);
}

void LCD_Goto(uint8_t row, uint8_t col){
    uint8_t addr = (row == 0) ? (0x00 + col) : (0x40 + col);
    LCD_Command(0x80 | addr);
}

void LCD_Print(const char *s){
    while(*s){
        LCD_Data((uint8_t)*s++);
    }
}

void LCD_Init(void){
    // Enable clocks for A, B, E
    SYSCTL_RCGCGPIO_R |= (1U << 0) | (1U << 1) | (1U << 4);
    while ((SYSCTL_PRGPIO_R & ((1U << 0) | (1U << 1) | (1U << 4))) == 0) {}

    // PA5, PA6 as digital outputs (RS, E)
    GPIO_PORTA_DIR_R   |= (LCD_RS | LCD_E);
    GPIO_PORTA_DEN_R   |= (LCD_RS | LCD_E);
    GPIO_PORTA_AMSEL_R &= ~(LCD_RS | LCD_E);
    GPIO_PORTA_AFSEL_R &= ~(LCD_RS | LCD_E);
    GPIO_PORTA_DATA_R  &= ~(LCD_RS | LCD_E);

    // PB4–PB7 as data outputs (D4–D7)
    GPIO_PORTB_DIR_R   |= LCD_PB_DMASK;
    GPIO_PORTB_DEN_R   |= LCD_PB_DMASK;
    GPIO_PORTB_AMSEL_R &= ~LCD_PB_DMASK;
    GPIO_PORTB_AFSEL_R &= ~LCD_PB_DMASK;
    GPIO_PORTB_DATA_R  &= ~LCD_PB_DMASK;

    // PE1–PE4 as data outputs (D0–D3)
    GPIO_PORTE_DIR_R   |= LCD_PE_DMASK;
    GPIO_PORTE_DEN_R   |= LCD_PE_DMASK;
    GPIO_PORTE_AMSEL_R &= ~LCD_PE_DMASK;
    GPIO_PORTE_AFSEL_R &= ~LCD_PE_DMASK;
    GPIO_PORTE_DATA_R  &= ~LCD_PE_DMASK;

    DelayMs(40);          // wait for power-up (>15 ms)

    // Function set: 8-bit, basic wake-up (3 times)
    LCD_Command(0x30);
    DelayMs(5);

    LCD_Command(0x30);
    DelayMs(5);

    LCD_Command(0x30);
    DelayMs(5);


    LCD_Command(0x38);    // function set
    LCD_Command(0x08);    // display OFF
    LCD_Command(0x01);    // clear display
    DelayMs(5);           // extra clear delay
    LCD_Command(0x06);    // entry mode: increment, no shift
    LCD_Command(0x0C);    // display ON, cursor OFF, blink OFF
}


// =====================================================
// KEYPAD – rows on PD3..PD0, cols on PC7..PC4
// =====================================================
void Keypad_Init(void){
    SYSCTL_RCGCGPIO_R |= (1U << 2) | (1U << 3); // Port C & D
    while ((SYSCTL_PRGPIO_R & ((1U << 2) | (1U << 3))) == 0) {}

    // PD0–PD3 as outputs (rows)
    GPIO_PORTD_DIR_R   |= 0x0F;
    GPIO_PORTD_DEN_R   |= 0x0F;
    GPIO_PORTD_AMSEL_R &= ~0x0F;
    GPIO_PORTD_AFSEL_R &= ~0x0F;
    GPIO_PORTD_PCTL_R  &= ~0x0000FFFF;

    // PC4–PC7 as inputs with pull-up (columns)
    GPIO_PORTC_DIR_R   &= ~0xF0;
    GPIO_PORTC_DEN_R   |= 0xF0;
    GPIO_PORTC_AMSEL_R &= ~0xF0;
    GPIO_PORTC_AFSEL_R &= ~0xF0;
    GPIO_PORTC_PCTL_R  &= ~0xFFFF0000;
    GPIO_PORTC_PUR_R   |= 0xF0;
}

char Keypad_GetKey(void){
    static const char keys[4][4] = {
        {'1','2','3','A'},
        {'4','5','6','B'},
        {'7','8','9','C'},
        {'*','0','#','D'}
    };

    const uint8_t rowBits[4] = { (1U<<3), (1U<<2), (1U<<1), (1U<<0) };
    const uint8_t colBits[4] = { (1U<<7), (1U<<6), (1U<<5), (1U<<4) };

    for (int row = 0; row < 4; row++) {
        GPIO_PORTD_DATA_R |= 0x0F;          // all high
        GPIO_PORTD_DATA_R &= ~rowBits[row]; // one low

        delayUs(50);

        uint8_t colsVal = GPIO_PORTC_DATA_R & 0xF0;
        if (colsVal != 0xF0) {
            for (int col = 0; col < 4; col++) {
                if ((colsVal & colBits[col]) == 0) {
                    while ((GPIO_PORTC_DATA_R & colBits[col]) == 0) {}
                    delayMs(10);
                    return keys[row][col];
                }
            }
        }
    }
    return 0;
}

// =====================================================
// GLOBAL SENSOR VALUES + DISPLAY MODE
// =====================================================
volatile float    g_tempC    = 0.0f;
volatile float    g_humidity = 0.0f;
volatile uint16_t g_lightRaw = 0;
volatile float    g_water_mm = 0.0f;

volatile uint8_t  g_displayMode = 1; // 1=T&H,2=Light,3=Water,4=Alert

// =====================================================
// LIGHTWEIGHT CSV PARSING (your earlier my_atof version)
// line: "22.9,50.6,2320,280.7"
// =====================================================
static float my_atof(const char *s){
    int sign = 1;
    long int_part = 0;
    long frac_part = 0;
    long frac_div  = 1;

    while (*s == ' ' || *s == '\t') s++;

    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') { s++; }

    while (*s >= '0' && *s <= '9') {
        int_part = int_part * 10 + (*s - '0');
        s++;
    }

    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') {
            frac_part = frac_part * 10 + (*s - '0');
            frac_div  *= 10;
            s++;
        }
    }

    float val = (float)int_part;
    if (frac_div > 1) {
        val += (float)frac_part / (float)frac_div;
    }
    return sign * val;
}

void parseSensorPacket(char *buffer)
{
    char *p = buffer;
    char *field_start = buffer;
    int field = 0;

    // skip leading "RX:" or spaces etc
    while (*p && ((*p < '0' || *p > '9') && *p != '-' && *p != '+')) {
        p++;
    }
    field_start = p;

    while (1) {
        char c = *p;

        if (c == ',' || c == '\0') {
            char saved = *p;
            *p = '\0';

            switch (field) {
            case 0: g_tempC    = my_atof(field_start); break;
            case 1: g_humidity = my_atof(field_start); break;
            case 2: g_lightRaw = (uint16_t)my_atof(field_start); break;
            case 3: g_water_mm = my_atof(field_start); break;
            default: break;
            }

            *p = saved;
            field++;
            if (c == '\0') break;
            field_start = p + 1;
        }

        if (c == '\0') break;
        p++;
    }
}

// =====================================================
// LCD SCREENS (static text, mode-based)
// =====================================================
void LCD_ShowScreen(void){


    LCD_Goto(1,0);  // second row, first column

    switch (g_displayMode) {
    case 1: // Temp & Humidity
        // 16 chars: "1:Temp/Humid    "
        LCD_Print("1:Temp/Humid    ");
        break;

    case 2: // Light
        // 16 chars: "2:Light Level   "
        LCD_Print("2:Light Level   ");
        break;

    case 3: // Water
        // 16 chars: "3:Water Level   "
        LCD_Print("3:Water Level   ");
        break;

    case 4: // Alert

				// Debug confirmation logic for report
				UART0_OutString("ALERT CHECK: Water = ");
				char dbg[16];
				sprintf(dbg, sizeof(dbg), "%.1f\r\n", g_water_mm);
				UART0_OutString(dbg);

				if (g_water_mm < 100.0f) {
        LCD_Print("A:ALERT LOW H2O ");
				} else {
        LCD_Print("A:Water OK      ");
				}
				break;


    default:
        g_displayMode = 1;
        LCD_ShowScreen();
        break;
    }
}



// =====================================================
// MAIN
// =====================================================
int main(void){
    SysTick_Init();
    UART0_Init();
    UART1_Init();
    LCD_Init();
    Keypad_Init();

    UART0_OutString("Tiva CSV + LCD + Keypad ready\r\n");

    LCD_Clear();
    LCD_Goto(0,0);
    LCD_Print("Waiting from ESP");
    LCD_Goto(1,0);
    LCD_Print("Press 1-3 or A  ");

    char    line[64];
    uint8_t idx = 0;

    while(1){
        // 1) Read CSV from ESP32 on UART1
        if (UART1_RxAvailable()) {
            char c = UART1_InChar();

            if (c == '\r' || c == '\n') {
                if (idx > 0) {
                    line[idx] = '\0';

                    UART0_OutString("RX: ");
                    UART0_OutString(line);
                    UART0_OutString("\r\n");

                    parseSensorPacket(line);

                    idx = 0;
                }
            } else {
                if (idx < sizeof(line) - 1) {
                    line[idx++] = c;
                } else {
                    idx = 0;  // overflow protection
                }
            }
        }

        // 2) Keypad menu
        char key = Keypad_GetKey();
        if (key != 0) {
            switch (key) {
            case '1':
                g_displayMode = 1;
                UART0_OutString("Mode: Temp & Humidity\r\n");
                LCD_ShowScreen();
                break;
            case '2':
                g_displayMode = 2;
                UART0_OutString("Mode: Light Level\r\n");
                LCD_ShowScreen();
                break;
            case '3':
                g_displayMode = 3;
                UART0_OutString("Mode: Water Level\r\n");
                LCD_ShowScreen();
                break;
            case 'A':
                g_displayMode = 4;
                UART0_OutString("Mode: Alert Screen\r\n");
                LCD_ShowScreen();
                break;
						
            default:
                // ignore other keys
                break;
            }
        }
    }
}


