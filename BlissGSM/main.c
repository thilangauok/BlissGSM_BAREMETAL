/*
 * main.c
 *
 * Created: 10/15/2025 11:15:12 AM
 * Author: Thilanga Ariyarathna, Blis4 Technologies Ltd.
 * Email: thilanga@blis4.co.nz
 */

#define F_CPU 16000000UL

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <string.h>
#include <stdbool.h>

// Defining relay output pins
#define RELAY1_PIN PD3
#define RELAY2_PIN PD2
#define RELAY3_PIN PD4
#define RELAY4_PIN PD5

// Buffer size
#define RX_BUFFER_SIZE 160
volatile char rx_buffer[RX_BUFFER_SIZE];
volatile uint8_t rx_index = 0;

// Function prototypes
void USART1_init(uint16_t ubrr);
void USART1_sendChar(char c);
void USART1_sendString(const char *str);
void relay_init(void);
void relay_control(uint8_t relay_num, bool state);
bool process_sms_command(const char *message, char *response_msg);
void send_sms(const char *number, const char *message);
void clear_buffer(void);
bool extract_sms_sender(const char *raw, char *number_out);
void resetModem(void);
void SIM800_init(void);
void SIM800_sendCommand(const char* cmd, char* responseBuffer, uint8_t maxLength);
char USART1_receiveChar(void);
void USART1_receiveLine(char* buffer, uint8_t maxLength);

// Modem reset (PB5 = Arduino D9)
void resetModem(void) {
	DDRB |= (1 << PB5);      // Set PB5 as output
	PORTB |= (1 << PB5);     // Set PB5 HIGH
	_delay_ms(3000);
	PORTB &= ~(1 << PB5);    // Set PB5 LOW
	_delay_ms(10000);        // Wait for modem to boot
}

// USART1 Initialization (used by SIM800)
void USART1_init(uint16_t ubrr) {
	UBRR1H = (ubrr >> 8);
	UBRR1L = ubrr;

	UCSR1B = (1 << RXEN1) | (1 << TXEN1) | (1 << RXCIE1); // Enable RX, TX, RX Interrupt
	UCSR1C = (1 << UCSZ11) | (1 << UCSZ10);              // 8-bit data
	sei(); // Enable global interrupts
}

// Send a single character
void USART1_sendChar(char c) {
	while (!(UCSR1A & (1 << UDRE1)));
	UDR1 = c;
}

// Send a string
void USART1_sendString(const char *str) {
	while (*str) {
		USART1_sendChar(*str++);
	}
}

// USART1 RX Interrupt - handles incoming characters into buffer
ISR(USART1_RX_vect) {
	char c = UDR1;
	if (rx_index < RX_BUFFER_SIZE - 1) {
		rx_buffer[rx_index++] = c;
		rx_buffer[rx_index] = '\0';  // Keep string null-terminated
	}
}

// Receive character (blocking)
char USART1_receiveChar(void) {
	while (!(UCSR1A & (1 << RXC1)));
	return UDR1;
}

// Receive full line until newline or buffer full
void USART1_receiveLine(char *buffer, uint8_t maxLength) {
	uint8_t i = 0;
	char c;
	do {
		c = USART1_receiveChar();
		if (i < maxLength - 1) {
			buffer[i++] = c;
		}
	} while (c != '\n');
	buffer[i] = '\0';
}

// Clear RX buffer
void clear_buffer(void) {
	rx_index = 0;
	rx_buffer[0] = '\0';
}

// SIM800 AT command with response
void SIM800_sendCommand(const char* cmd, char* responseBuffer, uint8_t maxLength) {
	USART1_sendString(cmd);
	USART1_sendString("\r\n");
	_delay_ms(500);
	USART1_receiveLine(responseBuffer, maxLength);
}

// Initialize SIM800 for Vodafone NZ
void SIM800_init(void) {
	USART1_init(103); // 9600 baud @ 16MHz
	_delay_ms(1000);

	USART1_sendString("AT\r\n");
	_delay_ms(500);

	USART1_sendString("AT+CSTT=\"vodafone\"\r\n");
	_delay_ms(500);

	USART1_sendString("AT+CMGF=1\r\n");
	_delay_ms(500);

	USART1_sendString("AT+CNMI=2,2,0,0,0\r\n");
	_delay_ms(500);
}

// Relay pin setup
void relay_init(void) {
	DDRD |= (1 << RELAY1_PIN) | (1 << RELAY2_PIN) | (1 << RELAY3_PIN) | (1 << RELAY4_PIN);
	PORTD &= ~((1 << RELAY1_PIN) | (1 << RELAY2_PIN) | (1 << RELAY3_PIN) | (1 << RELAY4_PIN));
}

// Control relay
void relay_control(uint8_t relay_num, bool state) {
	uint8_t pin;

	switch (relay_num) {
		case 1: pin = RELAY1_PIN; break;
		case 2: pin = RELAY2_PIN; break;
		case 3: pin = RELAY3_PIN; break;
		case 4: pin = RELAY4_PIN; break;
		default: return;
	}

	if (state) {
		PORTD |= (1 << pin);
	} else {
		PORTD &= ~(1 << pin);
	}
}

// Parse command and control relay
bool process_sms_command(const char *message, char *response_msg) {
	if (strstr(message, "R1O")) {
		relay_control(1, 0);
		strcpy(response_msg, "Relay 1 OFF");
		return true;
	} else if (strstr(message, "R1C")) {
		relay_control(1, 1);
		strcpy(response_msg, "Relay 1 ON");
		return true;
	} else if (strstr(message, "R2O")) {
		relay_control(2, 0);
		strcpy(response_msg, "Relay 2 OFF");
		return true;
	} else if (strstr(message, "R2C")) {
		relay_control(2, 1);
		strcpy(response_msg, "Relay 2 ON");
		return true;
	} else if (strstr(message, "R3O")) {
		relay_control(3, 0);
		strcpy(response_msg, "Relay 3 OFF");
		return true;
	} else if (strstr(message, "R3C")) {
		relay_control(3, 1);
		strcpy(response_msg, "Relay 3 ON");
		return true;
	} else if (strstr(message, "R4O")) {
		relay_control(4, 0);
		strcpy(response_msg, "Relay 4 OFF");
		return true;
	} else if (strstr(message, "R4C")) {
		relay_control(4, 1);
		strcpy(response_msg, "Relay 4 ON");
		return true;
	}
	return false;
}

// Extract phone number from SMS (simple version)
bool extract_sms_sender(const char *raw, char *number_out) {
	const char *start = strchr(raw, '"');
	if (!start) return false;

	start++; // move past first "
	const char *end = strchr(start, '"');
	if (!end) return false;

	strncpy(number_out, start, end - start);
	number_out[end - start] = '\0';
	return true;
}

// Send SMS message
void send_sms(const char *phoneNumber, const char *message) {
	USART1_sendString("AT+CMGF=1\r\n");
	_delay_ms(500);

	USART1_sendString("AT+CMGS=\"");
	USART1_sendString(phoneNumber);
	USART1_sendString("\"\r\n");
	_delay_ms(500);

	USART1_sendString(message);
	USART1_sendChar(26); // Ctrl+Z
	_delay_ms(1000);
}

int main(void) {
	relay_init();
	resetModem();
	SIM800_init();

	while (1) {
		if (rx_index > 0 && strstr((char *)rx_buffer, "+CMT:") != NULL) {
			char sender[20] = {0};
			char reply[32] = {0};

			if (extract_sms_sender((char *)rx_buffer, sender)) {
				if (process_sms_command((char *)rx_buffer, reply)) {
					send_sms(sender, reply);
				}
			}
			clear_buffer();
		}
	}
}
