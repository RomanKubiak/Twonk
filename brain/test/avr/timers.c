// every timer mode, flags and counters read back: what a program sees of them, as numbers on the serial port
#include <avr/io.h>
#include <avr/interrupt.h>
volatile unsigned ints;
ISR(TIMER0_COMPA_vect){ints+=1;} ISR(TIMER0_COMPB_vect){ints+=3;} ISR(TIMER0_OVF_vect){ints+=5;}
ISR(TIMER2_COMPA_vect){ints+=7;} ISR(TIMER2_COMPB_vect){ints+=11;} ISR(TIMER2_OVF_vect){ints+=13;}
ISR(TIMER1_COMPA_vect){ints+=17;} ISR(TIMER1_COMPB_vect){ints+=19;} ISR(TIMER1_OVF_vect){ints+=23;}
static void out(unsigned v){ for(signed char i=12;i>=0;i-=4){ unsigned char d=(v>>i)&15; while(!(UCSR0A&_BV(UDRE0))); UDR0=d<10?'0'+d:'a'+d-10; } while(!(UCSR0A&_BV(UDRE0))); UDR0=' '; }
int main(void){ UBRR0=0; UCSR0A=2; UCSR0B=_BV(TXEN0); 
 for(unsigned char m=0;m<16;m++){ ints=0; TCCR1A=m&3; TCCR1B=(m>>2)<<3; ICR1=700; OCR1A=m==1||m==5?100:400; OCR1B=60; TCNT1=0; TIFR1=0x2f; TIMSK1=7; sei(); TCCR1B|=1; for(volatile unsigned k=0;k<3000;k++); cli(); TCCR1B=0; TIMSK1=0; out(m<<8|0xa000); out(ints); }
 for(unsigned char m=0;m<8;m++){ if(m==4||m==6) continue; ints=0; TCCR0A=m&3; TCCR0B=(m>>2)<<3; OCR0A=200; OCR0B=60; TCNT0=0; TIFR0=7; TIMSK0=7; sei(); TCCR0B|=2; for(volatile unsigned k=0;k<3000;k++); cli(); TCCR0B=0; TIMSK0=0; out(m<<8|0xb000); out(ints); }
 for(unsigned char m=0;m<8;m++){ if(m==4||m==6) continue; ints=0; TCCR2A=m&3; TCCR2B=(m>>2)<<3; OCR2A=200; OCR2B=60; TCNT2=0; TIFR2=7; TIMSK2=7; sei(); TCCR2B|=3; for(volatile unsigned k=0;k<3000;k++); cli(); TCCR2B=0; TIMSK2=0; out(m<<8|0xc000); out(ints); }
 for(;;); }
