/*
 * Contador binario y ADC.c
 *
 * Created: 6/0/2026
 * Author:  Diego Gabriel Monyota Wilhelm
 * Description: contador binario de 8 bits y ADC con potenciómetro y displays en C
 */
/****************************************/
// Encabezado (Libraries)
#include <avr/io.h>
#include <avr/interrupt.h>

volatile uint8_t contador = 0;
volatile uint8_t actualizar_salida = 0;

//Tabla de segmentos 0-F a=PD0, g=PD1, f=PD2, c=PD3, e=PD4, d=PD5, b=PD6
static const uint8_t tabla_7seg[16] = {
    0x7D, // 0
    0x48, // 1
    0x73, // 2
    0x6B, // 3
    0x4E, // 4
    0x2F, // 5
    0x3F, // 6
    0x49, // 7
    0x7F, // 8
    0x4F, // 9
    0x5F, // A
    0x3E, // B
    0x35, // C
    0x7A, // D
    0x37, // E
    0x17  // F
};

//Variables para el multiplexado manejado por Timer1
volatile uint8_t digito_decenas  = 0;
volatile uint8_t digito_unidades = 0;
volatile uint8_t display   = 0;

//PD7 es el bit mas significativo del puerto D, se usa como salida para el led de alarma
#define LED_ALARMA PD7

void escribir_contador(uint8_t valor) {
    PORTB = (PORTB & 0xC0) | (valor & 0x3F);
    uint8_t bits_pc = ((valor >> 6) & 0x01) << 2; //cambio a valores de los bits más significativos en el puerto C (A2 y A3)
    bits_pc        |= ((valor >> 7) & 0x01) << 3;
    PORTC = (PORTC & 0xF3) | bits_pc;
}

//Encender led D7
void actualizar_alarma(uint8_t adc_val, uint8_t cont_val) {
    if (adc_val > cont_val) {
        PORTD |=  (1 << LED_ALARMA); //enciende el led si el valor del ADC es mayor que el contador binario
    } else {
        PORTD &= ~(1 << LED_ALARMA); //apaga el led si el valor del ADC es menor o igual al contador binario
    }
}

ISR(PCINT1_vect) {
    uint8_t a0 = !(PINC & (1 << PC0));  //A0 boton de incremento
    uint8_t a1 = !(PINC & (1 << PC1));  //A1 boton de decremento
    if (a0) {
        contador++; //sumar una unidad
    } else if (a1) {
        contador--; //restar una unidad
    }
    actualizar_salida = 1;
}

//ISR del Timer1 en modo CTC
ISR(TIMER1_COMPA_vect) {
    if (display == 0) {
        PORTC |=  (1 << PC5);                                    // apaga display de unidades
        PORTD = (tabla_7seg[digito_decenas])                     // carga segmentos de decenas
              | (PORTD & (1 << LED_ALARMA));                     //conserva el estado del led de alarma en PD7
        PORTC &= ~(1 << PC4);                                    // enciende display de decenas
    } else {
        PORTC |=  (1 << PC4);                                    // apaga display de decenas
        PORTD = (tabla_7seg[digito_unidades])                    // carga segmentos de unidades
              | (PORTD & (1 << LED_ALARMA));                     //conserva el estado del led de alarma en PD7
        PORTC &= ~(1 << PC5);                                    // enciende display de unidades
    }
    display ^= 1;                                          //alterna entre 0 y 1
}

// Configura el ADC para leer en A6, referencia AVCC, resultado alineado a la izquierda
// Con ADLAR=1, leyendo solo ADCH obtenemos los 8 bits más significativos (0-255)
void setup_ADC(void) {
    ADMUX  = (1 << REFS0)                       // referencia AVCC (5V)
           | (1 << ADLAR)                       // resultado alineado a la izquierda ? ADCH = 8 bits altos
           | (1 << MUX2) | (1 << MUX1);        // canal ADC6 (A6): MUX[3:0] = 0110
    ADCSRA = (1 << ADEN)                        // habilita el ADC
           | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0); // prescaler /128 ? ~125kHz
}

// Realiza una conversión ADC y devuelve los 8 bits más significativos (0-255)
uint8_t leer_ADC(void) {
    ADCSRA |= (1 << ADSC);          // inicia la conversión
    while (ADCSRA & (1 << ADSC));   // espera a que el hardware baje ADSC al terminar
    return ADCH;                     // con ADLAR=1, ADCH contiene los 8 bits más significativos
}

// Configura Timer1 en modo CTC para interrumpir cada 2ms
// Fórmula: OCR1A = (F_CPU / (prescaler * frecuencia)) - 1
// Con prescaler=8 y frecuencia=500Hz: OCR1A = (16000000 / (8 * 500)) - 1 = 3999
void setup_timer1(void) {
    TCCR1A = 0;                         // modo CTC requiere WGM11:WGM10 = 00
    TCCR1B = (1 << WGM12)              // WGM12=1: modo CTC, compara con OCR1A
           | (1 << CS11);              // prescaler /8
    OCR1A  = 3999;                     // interrumpe cada 2ms (500Hz)
    TIMSK1 = (1 << OCIE1A);           // habilita la interrupción por comparación A
}

void setup_pines(void) {
    DDRB |= 0x3F;          //bits 0-5 del puerto B como salidas
    PORTB &= ~0x3F;        //inician en 0

    //Del puerto C los dos bits más significativos del contador como salidas A2 y A3.
    DDRC |= (1 << PC2) | (1 << PC3);
    PORTC &= ~((1 << PC2) | (1 << PC3));

    //entradas, botones en A0 y A1, puerto C, como entradas
    DDRC  &= ~((1 << PC0) | (1 << PC1));
    PORTC |=  (1 << PC0)  | (1 << PC1);

    // A4 y A5 como salidas para los transistores de habilitación de cada display
    DDRC |= (1 << PC4) | (1 << PC5);
    PORTC |= (1 << PC4) | (1 << PC5); // ambos transistores apagados al inicio

    //Puerto D completo como salida para los 7 segmentos (a-g) y el led de alarma en PD7
    DDRD = 0xFF;
    PORTD = 0x00;
}

void setup_interrupciones(void) {
    PCICR  |= (1 << PCIE1); //interrupciones puerto C
    PCMSK1 |= (1 << PCINT8) | (1 << PCINT9); //interrupciones exclusivas para A0 y A1

    //Habilitar interrupciones globales
    sei();
}

int main(void) {
    setup_pines();
    setup_interrupciones();
    setup_ADC();
    setup_timer1();
    escribir_contador(contador);

    while (1) {
        if (actualizar_salida) {
            actualizar_salida = 0;
            escribir_contador(contador);
        }

        //Lee el potenciómetro en A6 y escala a 0-255 
        uint8_t voltaje = leer_ADC();

        //Separa el byte en dos nibbles para mostrar en los displays
        digito_decenas  = (voltaje >> 4) & 0x0F; //nibble alto (dígito más significativo)
        digito_unidades =  voltaje       & 0x0F; //nibble bajo (dígito menos significativo)

        //compara el valor del ADC con el contador y actualiza el led de alarma en D7
        actualizar_alarma(voltaje, contador);
    }
}
