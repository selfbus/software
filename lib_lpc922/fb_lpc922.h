/*
 *    _____ ________    __________  __  _______     __    ________  ____  ___    ______  __
 *   / ___// ____/ /   / ____/ __ )/ / / / ___/    / /   /  _/ __ )/ __ \/   |  / __ \ \/ /
 *   \__ \/ __/ / /   / /_  / __  / / / /\__ \    / /    / // __  / /_/ / /| | / /_/ /\  /
 *  ___/ / /___/ /___/ __/ / /_/ / /_/ /___/ /   / /____/ // /_/ / _, _/ ___ |/ _, _/ / /
 * /____/_____/_____/_/   /_____/\____//____/   /_____/___/_____/_/ |_/_/  |_/_/ |_| /_/
 *
 *  Copyright (c) 2014-2017 Stefan Haller
 *  Copyright (c) 2013-2014 Andreas Krieger
 *  Copyright (c) 2009-2013 Andreas Krebs <kubi@krebsworld.de>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 2 as
 *  published by the Free Software Foundation.
 */




#ifndef FB_LIB
#define FB_LIB

#ifdef LPC936
# include <p89lpc935_6.h>
#else
# include <P89LPC922.h>
#endif

// Optionen
//#define LOCK_VD_VERSION   // Schreibschutz Adresse 0x01-0x07 (ca. 89Byte extra) oder
//#define LOCK_DEVICE_ID    // Schreibschutz Adresse 0x01-0x06 (ca. 89Byte extra)
#ifndef LIB_NO_ADC_RESPONSE
#define ADC_RESPONSE      // Antwortet auf ADC Read Anfragen der ETS -> Geräte Info viel schneller! (ca. 73Byte extra)
#endif
//#define ACK_RESPONSE      // Flag-Array in dem die Adresse des Ringpuffers gesichert wird, dessen Objekt geackt wurde

// Optionen fuer Apps, die die lib aus dem Quelltext mitbauen (per -D an alle Module, siehe in8/build.sh).
// Ohne diese Schalter verhaelt sich die lib wie bisher.
//   LIB_NO_ADC_RESPONSE  ADC_RESPONSE weglassen (spart Code)
//   LIB_OBJVAL_16BIT     read_obj_value() liefert 16 statt 32 Bit (spart Code, Objekte max. 2 Byte)
//   LIB_NO_STACK_AUTO    fuer Bau OHNE --stack-auto: vom Interrupt mitbenutzte Funktionen reentrant
//   LIB_SENDGA_TABLE     Sende-GA je Objekt ueber die Assoziationstabelle suchen (erste Zuordnung)
//                        statt nur Eintrag Nummer objno zu pruefen (32 Byte idata)
#ifdef LIB_OBJVAL_16BIT
typedef unsigned int objval_t;
#else
typedef unsigned long objval_t;
#endif
#ifdef LIB_NO_STACK_AUTO
# define LIB_REENTRANT __reentrant
#else
# define LIB_REENTRANT
#endif
#define LIB_IDATA       // Puffer im direkt adressierbaren RAM (kuerzerer Code)

// Damit die Eclipse Code Analyse nicht so viele Warnungen anzeigt:
#ifndef SDCC
# define __interrupt(x)
# define __at(x)
# define __idata
# define __code
#endif

// Hardware
#define FBOUTC  P1_6    // Sendepin
#define TASTER  P1_7    // Pin fuer Programmiertaster
#define FBINC   P1_4    // Empfangspin
#define PWM     P1_2    // PWM-Pin
#define PORT    P0      // Port fuer 8-bit I/O
#define RECEIVE_INT_ENABLE  EX1     // Interrupt enable Flag fuer Empfang

// Pseudo-Objekte für Unicast senden
#define NCD_ACK                     129
#define READ_MASK_VERSION_RESPONSE  130
#define READ_PHYSADDR_RESPONSE      131
#define READ_MEMORY_RESPONSE        132
#define T_DISCONNECT                133
#define READ_ADC_RESPONSE           134
#define NCD_NAK                     135     // T_NAK mit Paketnummer vom Sender
#define T_DISCONNECT_OTHER          136     // T_Disconnect an disc_h/disc_l (fremder Verbindungswunsch)

// TPDU Befehlsgruppen
#define GROUP_PDU                   0x00
#define BROADCAST_PDU_SET_PA_REQ    0x00
#define BROADCAST_PDU_READ_PA       0x01
#define DATA_PDU_ADC_READ           0x41
#define DATA_PDU_MEMORY_OPERATIONS  0x42
#define DATA_PDU_MISC_OPERATIONS    0x43
#define CONNECT_PDU                 0x80
#define DISCONNECT_PDU              0x81
#define ACK_PDU                     0xC2    // T_ACK
#define NACK_PDU                    0xC3    // T_NAK

// APDU Befehle
#define SET_PHYSADDR_REQUEST        0XC0
#define READ_PHYSADDR_REQUEST       0X00
#define WRITE_MEMORY_REQUEST        0x80
#define READ_MEMORY_REQUEST         0x00
#define RESTART_REQUEST             0x80
#define READ_MASK_VERSION_REQUEST   0x00
#define WRITE_GROUP                 0x80
#define READ_GROUP_REQUEST          0x00



// EEPROM Adressen
#define RUNSTATE        0x0D    // run-state (0x00=stop, 0xFF=run)
#define ASSOCTABPTR     0x11    // Adresse des Pointers auf die Assoziations-Tabelle
#define COMMSTABPTR     0x12    // Adresse des Pointers auf die Kommunikationsobjekt-Tabelle
#define ADDRTAB         0x16    // Startadresse der Adresstabelle

// Replaced by USER USERRAM_ADDR_H
//#define USERRAMADDRH  0x1C

#define APPLICATION_RUN     (eeprom[RUNSTATE]==0xFF && !connected)&& !(status60&0x01)




// Konfiguriert den entsprechenden pin als bidirectional mit internem pull-up R
#define SET_PORT_MODE_BIDIRECTIONAL(pin) \
    if (pin<8) { \
        P0M1&=(0xFF-(1<<pin)); \
        P0M2&=(0xFF-(1<<pin)); \
    }



// Konfiguriert den entsprechenden pin als pushpull
#define  SET_PORT_MODE_PUSHPULL(pin) \
    if (pin<8) { \
        P0M1&=(0xFF-(1<<pin)); \
        P0M2|=(1<<pin); \
    }


// Konfiguriert den entsprechenden pin als input-only (high impedance, ohne pull-up R)
#define  SET_PORT_MODE_INPUT(pin) \
    if (pin<8) { \
        P0M1|=(1<<pin); \
        P0M2&=(0xFF-(1<<pin)); \
    }

// Konfiguriert den entsprechenden pin als ausgang mit open drain
#define  SET_PORT_MODE_OPENDRAIN(pin) \
    if (pin<8) { \
        P0M1|=(1<<pin); \
        P0M2|=(1<<pin); \
    }

#define START_WRITECYCLE \
    FMCON=0x00;

#define STOP_WRITECYCLE \
    FMCON=0x68;

#define WRITE_BYTE(addrh, addrl, zdata) { \
        FMADRH=(addrh&0x01) + USERRAM_ADDR_H; \
        FMADRL=addrl; \
        FMDATA=zdata;}


// Globale Variablen
extern LIB_IDATA unsigned char telegramm[23];
extern LIB_IDATA unsigned char tx_buffer[8];
extern unsigned char telpos;            // Zeiger auf naechste Position im Array Telegramm
extern volatile __bit interrupted;      // wird durch interrupt-routine gesetzt. so kann eine andere routine pruefen, ob sie unterbrochen wurde
extern volatile unsigned char fb_state;
#ifdef ACK_RESPONSE
extern volatile unsigned char acked_tx_buffer_adresses;
#endif
extern volatile __bit connected;
extern __bit ack, nack, tel_arrived, tel_sent, wait_for_ack;
extern __bit send_ack, send_nack;
extern unsigned char tx_nextwrite, tx_nextsend, status60;
extern unsigned char connected_timeout;
extern __bit wait_tack;

#ifdef LPC936
    #define USERRAM_ADDR 0x3800
    #define restart_hw  restart_hw_lpc936
#else
    #define USERRAM_ADDR 0x1C00
#endif
#define USERRAM_ADDR_H (USERRAM_ADDR / 256)

#define EEPROM_ADDR (USERRAM_ADDR + 0x100)
#define EEPROM_ADDR_H (EEPROM_ADDR / 256)

//extern __code unsigned char __at(USERRAM_ADDR) userram[255]; // Bereich im Flash fuer User-RAM
extern __code unsigned char __at(EEPROM_ADDR)  eeprom[255];  // Bereich im Flash fuer EEPROM



// Funktionen
void X1_int(void) __interrupt (2);
void T1_int(void) __interrupt (3) ;
void init_rx(void) ;
void init_tx(void) ;

unsigned char gapos_in_gat(unsigned char gah, unsigned char gal) LIB_REENTRANT;
__bit build_tel(unsigned char objno) ;
__bit send_obj_value(unsigned char objno);
void restart_hw(void);
#ifdef LIB_SENDGA_TABLE
void init_send_gapos(void);  // Sende-GA Tabelle aus Assoziationstabelle aufbauen
#endif
void tl_tick(void);         // Transportschicht-Timer, alle 65 ms aufrufen (Verbindungs- und Quittungs-Timeout)
void tl_disconnect(void);   // Verbindung abbauen (T_Disconnect senden)
void process_tel(void);     // Interrupt von Timer 1, 370us keine Busaktivitaet seit letztem Byte,
                            // d.h. Telegramm wurde komplett uebertragen
//void write_memory(void);  // write_memory_request - empfangene Daten in Speicher schreiben
void set_pa(void);          // neue phys. Adresse programmieren
unsigned char read_objflags(unsigned char objno);   // Objektflags lesen
unsigned char read_objtype(unsigned char objno);    // Objekttyp lesen
unsigned char ee(unsigned char adr) __reentrant;    // eeprom[adr] lesen (kompakter als Inline-Zugriff)
//OBSOLETE: unsigned char find_first_objno(unsigned char gah, unsigned char gal);


// Funktionen in APP
extern void write_value_req(unsigned char objno) ;      // Routine zur Verarbeitung eingegegangener Telegramme zum Schreiben eines Objektwertes
extern void read_value_req(unsigned char objno) ;       // Objektwerte lesen angefordert
extern objval_t read_obj_value(unsigned char objno) LIB_REENTRANT;  // gibt den Wert eines Objektes zurueck
extern void restart_app(void) ;         // Alle Applikations-Parameter zuruecksetzen


#endif
