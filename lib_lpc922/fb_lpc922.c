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



#include "fb_lpc922.h"


unsigned char conh, conl;   // bei bestehender Verbindung phys. Adresse des Kommunikationspartners
unsigned char pcount;       // Paketzaehler, Gruppenadresszaehler
unsigned char mem_length, mem_adrh, mem_adrl, senders_pcount;   // laenge bei memory_read_request

LIB_IDATA unsigned char telegramm[23];
LIB_IDATA unsigned char tx_buffer[8];     // Ringspeicher fuer zu sendende Telegramme
#ifdef LIB_SENDGA_TABLE
__idata unsigned char send_gapos[32];     // Sende-GA (Position in GA-Tabelle) je Objekt, 0xFE = keine
#endif
unsigned char telpos;           // Zeiger auf naechste Position im Array Telegramm
unsigned char cs;               // checksum
unsigned char fbrx_byte, fb_pattern;
volatile unsigned char fb_state, repeat_count;
#ifdef ACK_RESPONSE
volatile unsigned char acked_tx_buffer_adresses;
#endif
unsigned char __at(0x00) RAM[00]; //nur fuer die Debug Ausgabe


//__code unsigned char __at(USERRAM_ADDR) userram[255];// Bereich im Flash fuer User-RAM
__code unsigned char __at(EEPROM_ADDR) eeprom[255];  // Bereich im Flash fuer EEPROM

__bit parity_ok;            // Parity Bit des letzten empfangenen Bytes OK
volatile __bit interrupted; // Wird durch interrupt-routine gesetzt. So kann eine andere Routine pruefen, ob sie unterbrochen wurde
__bit fb_parity, ack, nack, its_me, tel_arrived, tel_sent, fbtx_bit, wait_for_ack;
__bit send_ack, send_nack;
volatile __bit connected;   // Verbindung aufgebaut
unsigned char tx_nextwrite, tx_nextsend;
unsigned char status60;     // Statusbyte, das normalerweise im userram an Adresse 0x60 steht
unsigned char connected_timeout;
__bit telegramm_ok;

// Transportschicht (Style 3, KNX 3/3/4 5.4.3)
unsigned char seq_rcv;          // erwartete Folgenummer (Bits 5..2) im naechsten T_Data_Connected vom Partner
unsigned char tl_ack_timer, tl_rep, tl_last_resp;   // Warten auf T_ACK fuer die eigene Antwort
unsigned char disc_h, disc_l;   // Absender fuer T_Disconnect an fremden Verbindungswunsch
__bit wait_tack;                // OPEN_WAIT: eigene Antwort noch nicht per T_ACK bestaetigt
__bit desc_unsup;               // A_DeviceDescriptor_Read mit nicht unterstuetztem Typ

// Sicherungsschicht
unsigned char last_src_h, last_src_l, last_cs;  // letztes korrekt empfangenes Telegramm (Wiederholung erkennen)
__bit rx_err;                   // Paritaetsfehler im laufenden Telegramm
__bit busy;                     // BUSY bzw. NAK+BUSY empfangen





static void rx_wait(unsigned char th);

void X1_int(void) __interrupt (2)       // Flanke des Startbits laest int1 aus
{
                    //                          5 (3..8) cycle Einsprung
    EX1=0;          // int1 stoppen             1 cycle = 0,27127us
    TR1=0;          // Timer 1 stoppen
    TMOD=(TMOD & 0x0F) + 0x20;  // Timer 1 als 8-Bit autoreload
    TL1=53;//108;//128;     // Timer laden so dass in state 2 bei 75µs abgefragt wird
    TH1=128;//128;          // autoreload auf 35µs setzen (gilt fuer sprung von 2 auf 3)
    TF1=0;          // Timer1-flag loeschen     1 cycle
    TR1=1;          // Timer1 starten           1 cycle
    ET1=1;          // Timer1-int aktiv         1 cycle
    fb_state=2;     // naechster state
    fb_parity=0;    // Parity Bit loeschen
    parity_ok=1;    // wird bei Fehler geloescht
    fb_pattern=0;
    fbrx_byte=0;
    interrupted=1;  // signalisiert app, dass unterbrochen wurde
}



void T1_int(void) __interrupt (3)   // Timer 1 Interrupt
{
                                                // 5 (3..8) cycle Einsprung
    __bit fbrx_bit;                             // 30 cycle push etc.
    unsigned char send_byte;

    switch (fb_state){

    // Empfang aktiv, Busfrei counter runterzaehlen und wenn Bus frei, dann Sendespeicher
    // pruefen und ggf. Senden initiieren
    case 0:
        TR1=0;          // Timer 1 stoppen
        TMOD=(TMOD & 0x0F) + 0x20;  // Timer 1 als 8-Bit autoreload
        TL1=128;        // Timer laden
        TH1=128;
        TF1=0;          // Timer1-flag loeschen     1 cycle
        TR1=1;          // Timer1 starten           1 cycle
        if(tx_nextsend != tx_nextwrite) {           // wenn zu sendendes Objekt vorhanden

        unsigned char objno=tx_buffer[tx_nextsend];
        __bit build_ok=0;
        objval_t objvalue;
        unsigned char gapos=0xFE;
        unsigned char objtype=0;
        unsigned char n, length;
        __bit type, repeatflag;

        repeatflag=objno&0x20;

            if(objno<128) { // Multicast
                type=(objno&0x40);  // bei Multicast ist type0 normal und type1 response telegramm
                objno&=0x1F;

                objvalue=read_obj_value(objno);     // Objektwert lesen

#ifdef LIB_SENDGA_TABLE
                // Sende-Gruppenadresse = erste Zuordnung des Objekts in der Assoziationstabelle,
                // vorberechnet in init_send_gapos() (Suche hier im Interrupt waere zu langsam)
                gapos=send_gapos[objno];
#else
                // Adresse in der Assoziationstabelle suchen (nur Eintrag Nummer objno)
                n=eeprom[ASSOCTABPTR]+1+2*objno;
                if(ee(n+1)==objno) gapos=ee(n);
#endif

                if (gapos!=0xFE) // wenn keine Gruppenadresse hinterlegt nix tun
                {
                    n=eeprom[COMMSTABPTR]+objno+objno+objno+3;  // Adresse obj flags für Priorität holen

                    telegramm[0]=0xB0 |((ee(n)&0x03)<< 2);  // die prio ins erste Byte des tele einfügen
                    telegramm[1]=eeprom[ADDRTAB+1];
                    telegramm[2]=eeprom[ADDRTAB+2];
                    telegramm[3]=ee(ADDRTAB+1+gapos*2);
                    telegramm[4]=ee(ADDRTAB+2+gapos*2);
                    telegramm[6]=0x00;
                    if (type) telegramm[7]=0x40;    // read_value_response Telegramm (angefordert)
                    else telegramm[7]=0x80;         // write_value_request Telegramm (nicht angefordert)

                    objtype=ee(n+1);            // eine Adresse höher ist objecttype

                    if(objtype>6) length=objtype-5; else if(objtype==6) length=2; else length=1;  // 7 Bit: eigenes Datenbyte
                    telegramm[5]=0xE0+length;
                    if (length>1) telegramm[length+6]=objvalue; else telegramm[7]+=(objvalue&0x3F);
                    if (length>2) telegramm[length+5]=objvalue>>8;
#ifndef LIB_OBJVAL_16BIT
                    if (length>3) telegramm[length+4]=objvalue>>16;
                    if (length>4) telegramm[length+3]=objvalue>>24;
#endif
                    // length 6..8..10..14 nicht unterstuetzt
                    build_ok=1;
                }
            }
            else {      // Unicast
                telegramm[0]=0xB0;              // Control Byte
                telegramm[1]=eeprom[ADDRTAB+1]; // Quelladresse ist phys. Adresse
                telegramm[2]=eeprom[ADDRTAB+2];
                telegramm[3]=conh;
                telegramm[4]=conl;

                switch(objno&0x1F) {
                case 1: // NCD ACK Quittierung (129) mit Paketnummer vom Sender, nicht der Eigenen!!!
                    telegramm[5]=0x60;                  // DRL
                    telegramm[6]=senders_pcount + 0xC2; // Bit 6,7(TCPI = 11 NCD Quittierung) und Bit 0,1 (10=ACK)
                    break;
                case 2: // read mask response (130)
                    telegramm[5]=0x63;                  // DRL
                    telegramm[6]=pcount + 0x43;         // bei response immer eigene Paketnummer senden
                    telegramm[7]=0x40;
                    telegramm[8]=0x00;                  // Medium Type 0 (TP1), FW Type 0
                    telegramm[9]=0x12;                  // FW Version 1.2 (Maskenversion 1.2 = BCU1)
                    if (desc_unsup) {                   // anderer Descriptor-Typ: Antwort mit Typ 63, ohne Daten
                        telegramm[5]=0x61;
                        telegramm[7]=0x7F;
                    }
                    break;
                case 3: // read PA response (131)
                    telegramm[3]=0x00;          // Zieladresse auf 0000, da Broadcast
                    telegramm[4]=0x00;
                    telegramm[5]=0xE1;          // DRL
                    telegramm[6]=0x01;
                    telegramm[7]=0x40;
                    break;
                case 4: // memory_read_response (132)
                    for(n=0;n<mem_length;n++) {
                        length=mem_adrl+n;
                        if (mem_adrh) length=ee(length);        // 0x01xx: EEPROM
                        else length=(length==0x60)?status60:0;  // 0x00xx: nur Systemstatus 0x60
                        telegramm[n+10]=length;
                    }
                    telegramm[5]=mem_length+0x63;       // DRL (Anzahl Bytes + 3)
                    telegramm[6]=pcount|0x42;           // eigener Paketzaehler, TCPI und ersten beiden Befehlsbits
                    telegramm[7]=mem_length|0x40;       // letzten 2 Befehlsbits
                    telegramm[8]=mem_adrh;
                    telegramm[9]=mem_adrl;
                    break;
                case 8: // T-disconnect an fremden Absender (136)
                    telegramm[3]=disc_h;
                    telegramm[4]=disc_l;
                case 5: // T-disconnect (133)
                    telegramm[5]=0x60;
                    telegramm[6]=0x81;
                    if ((objno&0x1F)==5) connected=0;
                    break;
                case 7: // NCD NAK Quittierung (135) mit Paketnummer vom Sender
                    telegramm[5]=0x60;
                    telegramm[6]=senders_pcount + 0xC3;
                    break;
    #ifdef ADC_RESPONSE
                case 6: // READ_ADC_RESPONSE (134)
                    telegramm[5]=0x64;                  // DRL
                    telegramm[6]=pcount |0x41;          // eigener Paketzaehler, TCPI und erstes Befehlsbit
                    telegramm[7]=mem_adrh |0x40;        // ARCRead Response for selected channel
                    telegramm[8]=mem_adrl;              // Requested sample count
                    telegramm[9]=0x05;                  // ADC1 Bus Voltage 0x0610 = 29.1V (ADC = U/0.1875)
                    telegramm[10]=0xA0;                 // 0x0602=28.8V, 0x0605=28.9V, 0x0642=30V, 0x0648=30.2V
                    break;                              // ADC4 PEI Type 0x0610 = PEI 15, 0x05A0 = PEI 14
    #endif
                }
                build_ok=1;
            }
        if(repeatflag) telegramm[0]&=0xDF;      // Wiederholungsbit loeschen fuer Wiederholtelegramm


            if(build_ok){//(build_tel(tx_buffer[tx_nextsend])) {    // wenn Telegramm gebildet werden konnte
                EX1=0;              // Um zu vermeiden dass man in die Abfrage hinein-empfaengt
                if(!fb_state) {     // nur bilden wenn vorher kein rx_intit durch ext int kam
                    if((tx_buffer[tx_nextsend]&0x20)==0) {  // wenn erstmaliges Senden des Objektes
                        tx_buffer[tx_nextsend]|=0x20;       // Bit fuer "wird gerade gesendet"
                        repeat_count=0;                     // Wiederholungszaehler fuer nicht geackte Telegramme
                    }
                    if (repeat_count<4) init_tx();          // Senden starten
                    else {      // wenn bereits 4 x wiederholt oder erfolgreich gesendet(geackt) -> naechstes Objekt
                        tx_nextsend++;
                        tx_nextsend&=0x07;
                        wait_for_ack=0;
                        init_rx();
                        TR1=0;  // hier nicht noch einmal die ganze busfree Zeit warten
                        TH1=0xF0;
                        TL1=0x00;
                        TR1=1;
                    }
                }
                EX1=1;  // ext1 int einschalten falls Empfang...
            }
            else {
                tx_nextsend++; // hier Zeiger erhoehen wenn Telegramm nicht gebildet werden konnte
                tx_nextsend&=0x07;
            }
        }
        else {
            TR1=0;      // nichts mehr zu tun, also statemachine stoppen
            EX1=1;      // sicherstellen, dass ext. Int. 1 aktiv ist
        }
        break;


    case 2: // T=75us
        fbrx_bit=!IE1;              // Flipflop des ext. Int. 1 auslesen, ist 1 bei fallender Flanke am Pin
        IE1=0;                      // Flipflop zuruecksetzen
        fb_state=3;                 // naechster state: 3
        TH1=0;                      // reload auf 70µs (zeit swischen state 3 und 2)
        if(fb_pattern==0) {         // fb_pattern=0 bedeutet, dass bisher nur das Startbit empfangen wurde
            fb_pattern=1;           // 70us nach Startbit, als naecstes kommt Datenbit 0
            ack=0;                  // Empfang eines neuen Bytes, also ack/nack Flags zuruecksetzen
            nack=0;
            busy=0;
        }
        else {                      // Daten oder Parity Bit
            if(fb_pattern<129) {                    // Daten-Bit LSB first
                if(fbrx_bit) {
                    fb_parity=!fb_parity;           // Paritybit berechnen
                    fbrx_byte+=fb_pattern;          // Datenbit speichern
                }
                fb_pattern=fb_pattern<<1;           // naechstes Bit
                if(fb_pattern==0) fb_pattern=129;   // alle Daten-Bits gelesen, Parity-Bit folgt
            }
            else {                                  // Parity-Bit wurde empfangen
                TR1=0;
                TF1=0; // pruefen ob erforderlich!!!
                if(fb_parity!=fbrx_bit) parity_ok=0;    // Parity Error
                if (telpos==0 && parity_ok) {           // erstes empfangenes Byte: Quittung?
                    if (fbrx_byte==0xCC) ack=1;         // ACK empfangen
                    if (fbrx_byte==0x0C) nack=1;        // NACK empfangen
                    if (fbrx_byte==0xC0 || fbrx_byte==0x00) busy=1; // BUSY, NAK+BUSY (wird wie BUSY behandelt)
                }
                if (!ack && !nack && !busy && telpos<=22) { // Datenbyte empfangen, pointer auf Arraygroesse begrenzen
                    telegramm[telpos]=fbrx_byte;        // Byte speichern (auch mit Paritaetsfehler, dann NACK)
                    cs^=fbrx_byte;                      // Checksum berechnen
                    telpos++;                           // Telegrammzeiger erhoehen
                }
                if (!parity_ok) rx_err=1;               // Telegramm gestoert

                if (wait_for_ack) {                     // es wird ein ACK erwartet
                    wait_for_ack=0;                     // Flag zurücksetzen, da wir es ja gerade abarbeiten
                    if (ack && parity_ok) {             // ACK empfangen und auch erwartet
                        repeat_count=4;                 // keine Wiederholtelegramme mehr senden
#ifdef ACK_RESPONSE
                        acked_tx_buffer_adresses|=(1<<tx_nextsend);
#endif
                    }
                    rx_wait((busy && parity_ok) ? 0x1E : 0xB0); // BUSY: nach 150 Bitzeiten wiederholen, sonst 53
                }
                else {                                  // kein ACK erwartet
                    if (!ack && !nack && !busy) {       // Datenbyte (bei Paritaetsfehler weiter empfangen, dann NACK)
                        TMOD=(TMOD & 0x0F) +0x10;       // Timer 1 als 16-Bit Timer
                        TH1=0xFA;//0xFA;                // Timer 1 auf Timeout-Position setzen (370us)
                        TL1=0x70;//4f 0xAB; (bis hierher sinds 91Âµs)
                        TR1=1;
                        fb_state=4;                     // naechster state: timeout = Telegramm fertig
                        EX1=1;                          // int1 aktiv, falls noch ein Byte kommt
                    }
                    else rx_wait(0xB0);                 // fremde Quittung: danach 53 Bitzeiten Busfrei
                }
            }
        }
        break;

    case 3: // T=104us=0us
        TH1=128;// reload auf 35µs (Zeit zwischen State 2 und 3)
        fb_state=2;//1
        break;

    case 4: //  Timeout, d.h. Telegramm-Ende
        if (((telegramm[0]&0xD3)==0x90) && (telpos>7)) { // Telegramm Standard Frame und mindestens 7 Bytes, da sonst ein NACK wenig Sinn macht
            TR1=0;
            TMOD=(TMOD & 0x0F) +0x10;   // Timer 1 als 16-Bit Timer
            TH1=0xEF;                   // Timer 1 auf ACK / NACK -Position setzen (15 Bit Pause = 2708µs (26 Bit) nach Beginn Startbit vom letzten Datenbyte)
            TL1=0x42;
            TR1=1;
            its_me=0;                   // indiziert, ob dieses Geraet adressiert wurde
            if(telegramm[5]&0x80) {
                if (gapos_in_gat(telegramm[3],telegramm[4])!=0xFF) its_me=1;    // Gruppenadresse
                if (telegramm[3]==0 && telegramm[4]==0) its_me=1;               // Broadcast
            }
            else if(telegramm[3]==eeprom[ADDRTAB+1] && telegramm[4]==eeprom[ADDRTAB+2]) its_me=1;   // phys. Adresse
            //checken ob Telegramm ok ist
                if ((cs==0xFF)&&((telegramm[5]&0x0F)+8)== (telpos)&& !rx_err)
                {
                    telegramm_ok=1;
                    // Wiederholung (Repeat-Flag 0) des direkt vorher korrekt empfangenen Telegramms nur quittieren
                    // (KNX 3/2/2 2.4.2); Pruefzeichen ohne Einfluss des Repeat-Flags vergleichen
                    {
                        unsigned char r_flag=telegramm[0]&0x20, sh=telegramm[1], sl=telegramm[2];
                        send_byte=telegramm[telpos-1]^r_flag;
                        if(its_me && (r_flag || sh!=last_src_h || sl!=last_src_l || send_byte!=last_cs)) tel_arrived=1;
                        last_src_h=sh;
                        last_src_l=sl;
                        last_cs=send_byte;
                    }
                }
            fb_state=5;                 // naechster state: ACK-Position erreicht
        }
        else {                          // Telegramm soll nicht per ACK bestaetigt werden
            init_rx();                  // wieder in den Empfang zurück
        }
        break;

    case 5: // ACK-Position erreicht
        TR1=0;
        if (telegramm_ok) { // Checksum und Laenge OK
            if (its_me) {               // Gerät adressiert
                send_ack=1;
                init_tx();              // Senden initiieren
                wait_for_ack=0;         // bei ACK senden nicht erneut auf ACK warten
            }
            else init_rx();             // Gerät nicht adressiert, also zurück zu Empfang
        }
        else if (its_me) {              // Checksum oder Parity nicht OK: NACK nur wenn adressiert
            send_nack=1;
            init_tx();
            wait_for_ack=0;             // bei NACK senden nicht erneut auf ACK warten
        }
        else init_rx();                 // nicht adressiert: gestoertes Telegramm ignorieren
        break;



    case 10:    // Byte Senden, T=0us
        send_byte=telegramm[telpos];
        if (send_ack) send_byte=0xCC;
        if (send_nack) send_byte=0x0C;
        EX1=0;                  // Empfang verhindern
        if(fb_state==10){
            if (fb_pattern<=128) {          // Startbit und Datenbits (pattern=0:startbit, 1 2 4 8 .. 128 Datenbits, 129 parity)
                if ((send_byte & fb_pattern)==0) {  // wenn Bit logisch 0 ist
            //  P1_0=0;
                    FBOUTC=1;                       // Bus runter ziehen
            //  P1_0=1;
                    fbtx_bit=0;                     // fbtx_bit dient zur spaeteren Kollisionspruefung
                    fb_parity=!fb_parity;           // Parity-Bit berechnen
                }
                else fbtx_bit=1;
                if (fb_pattern==0) {                // wenn Startbit: parity zuruecksetzen
                    fb_pattern=1;                   // auf erstes Datenbit zeigen
                    fb_parity=0;
                }
                else fb_pattern=fb_pattern<<1;      // naechstes Datenbit
                if(fb_pattern==0) fb_pattern=129;   // alle Daten-Bits gesendet, Parity-Bit folgt
                fb_state=11;
            }
            else {                          // Paritybit senden
                if (!fb_parity) {           // wenn Parity-Bit logisch 0
                    FBOUTC=1;               // Bus runterziehen
                    fbtx_bit=0;             // fbtx_bit dient zur spaeteren Kollisionspruefung
                }
                else fbtx_bit=1;
                telpos++;                   // naechstes Byte
                fb_pattern=0;               // wieder mit Startbit beginnen
                fb_state=13;                // Pruefen ob Telegramm fertig
            }
            TH1=18; //reload 70µs -delay interrupt (von state 11 auf 13)
        }
        break;

    case 11:    // Sendestufe aus, T=35us
        if(telpos==0 && fb_pattern==1) {    // 1. Byte Startbit
            repeat_count++;     // angefangener Sendeversuch, also Zaehler erhoehen
        }
        FBOUTC=0;               // Sendestufe aus
        if (fbtx_bit & IE1) {   // Kollision
            wait_for_ack=0;
            init_rx();          // Senden abbrechen und Empfang initialisieren
        }
        else {
            fb_state=10;//12;
            TH1=110;            // 35µs + delay (von state 10 auf 11)
        }
        IE1=0;                  // Flipflop loeschen
        break;
/*
    case 12:    // T=70us
        fb_state=10;
        break;
*/
    case 13:    // Byte uebertragen, T=35us, pruefen ob Telegramm fertig
        FBOUTC=0;
        TR1=0;
        TMOD=(TMOD & 0x0F) +0x10;       // Timer 1 als 16-Bit Timer
        TH1=0xFB;                       // Timer 1 auf Interbyte Abstand setzen (3 Bit Pause = 312Âµs
        TL1=0x90;
        TR1=1;
        if (send_ack || send_nack) {    // ACK/NACK senden
            init_rx();                  // ACK senden abgeschlossen, also statemachine auf Anfang
        }
        else {  // Datenbyte senden
            if (telpos>((telegramm[5]&0x0F)+7)) {   // Telegramm fertig gesendet
                tel_sent=1;
                init_rx();              // Telegramm senden abgeschlossen, ggf. wiederholen wenn nicht geackt wird
            }
            else fb_state=14;           // naechstes Byte: Interbyte Abstand einhalten
        }
        IE1=0;
        break;

    case 14:    // Interbyte Abstand erreicht (=Stopbit + 2 Bit)
        TR1=0;
        TMOD=(TMOD & 0x0F) +0x20;       // Timer 1 als 8-Bit autoreload
        TH1=110;                        // Timer 1 auf 104/3 us laden
        TL1=128;
        TF1=0;
        TR1=1;
        fb_state=10;
        break;

//  default:
        //fb_state++;   // bei allen nicht angegebenen states nur state erhoehen
    }
    interrupted=1;  // zeigt der app, dass sie unterbrochen wurde
}


// Empfang initiieren und Busfrei-Zeit setzen: th=0xB0 -> 53 Bitzeiten, 0x1E -> 150 Bitzeiten
static void rx_wait(unsigned char th)
{
    init_rx();
    TR1=0;
    TH1=th;
    TL1=0x80;
    TR1=1;
}


void init_rx(void)  // Empfangen initiieren (statemachine auf Anfang)
{
    fb_state=0;
    IE1=0;
    TR1=0;
    ET1=0;
    cs=0;
    telpos=0;
    TR1=0;
    TMOD=(TMOD & 0x0F) +0x10;   // Timer 1 als 16-Bit Timer
    TH1=0x89;                   // busfree Zeit = 15 Bit (auf ACK) + 11 Bit (ACK) + 53 Bit
    TL1=0xAF;
    send_ack=0;
    send_nack=0;
    TF1=0;
    TR1=1;
    EX1=1;
    ET1=1;
    telegramm_ok=0;
    rx_err=0;
}


void init_tx(void)      // Checksum des Telegramms berechnen und Senden initiieren
{
    unsigned char n, cs_pos;

    TR1=0;
    TMOD=(TMOD & 0x0F) +0x20;       // Timer 1 als 8-Bit autoreload
    TH1=110;                        // von state 10 auf 11
    TL1=128;                        // von hier bis state 10
    TF1=0;

    cs_pos=(telegramm[5]&0x0F)+7;   // Position der Checksum im Telegramm
    cs=0xFF;
    for(n=0;n<cs_pos;n++) {
        cs^=telegramm[n];           // Checksum berechnen
    }
    telegramm[cs_pos]=cs;           // Checksum hinter Nutzdaten anfaegen
    ack=0;
    nack=0;
    wait_for_ack=1;

    fb_state=10;                    // naechster state: senden
    fb_pattern=0;                   // naechstes zu sendendes Bit, 0=Startbit
    telpos=0;                       // naechstes zu sendende Byte
    EX1=0;                          // ext. int1 inaktiv
    TR1=1;                          // Timer 1 starten
    ET1=1;                          // Timer 1 int. aktiv
}





// ermittelt die Position einer GA in der GA-Tabelle, 0xFF falls nicht gefunden
unsigned char gapos_in_gat(unsigned char gah, unsigned char gal) LIB_REENTRANT
{
    unsigned char ga_position,n;

    ga_position=0xFF;   // default return Wert 0xFF = nicht gefunden
    if (eeprom[ADDRTAB]<0xFF){
        if (eeprom[ADDRTAB]) {
            for (n=eeprom[ADDRTAB]-1;n;n--) {
                if (gah==eeprom[ADDRTAB+n*2+1] && gal==eeprom[ADDRTAB+n*2+2])
                    ga_position=n;
            }
        }
    }
    return (ga_position);
}






__bit send_obj_value(unsigned char objno)
{
    __bit success=0;

    if (objno < 0x40 && (read_objflags(objno) & 0x44) != 0x44)
    {
        success=1;
    }
    else if(tx_nextsend!=((tx_nextwrite+1)&0x07)) {
        tx_buffer[tx_nextwrite]=objno;
        tx_nextwrite++;
        tx_nextwrite&=0x07;
        success=1;
    }

    TR1=1;  // statemachine starten falls vorher in state 0 gestoppt
    return(success);
}




// Transportschicht: eigene Antwort senden und auf T_ACK warten (A7)
static void tl_send(unsigned char objno)
{
    tl_last_resp=objno;
    tl_rep=0;
    tl_ack_timer=0;
    wait_tack=1;
    send_obj_value(objno);
}

// Transportschicht: Verbindung abbauen (A6)
void tl_disconnect(void)
{
    connected=0;
    wait_tack=0;
    send_obj_value(T_DISCONNECT);
}

// Transportschicht: alle 65 ms von der App aufrufen. Verbindungs-Timeout 6 s (E16),
// Quittungs-Timeout 3 s mit bis zu 3 Wiederholungen (E17/E18)
void tl_tick(void)
{
    if (connected) {
        if (++connected_timeout >= 92) tl_disconnect();
        else if (wait_tack && ++tl_ack_timer >= 46) {
            tl_ack_timer=0;
            if (tl_rep<3) {
                tl_rep++;
                send_obj_value(tl_last_resp);
            }
            else tl_disconnect();
        }
    }
}

// Neustart, nachdem die Quittung (T_ACK) gesendet ist
// Bei bestehender Verbindung vorher T_Disconnect senden (wie die sblib): Calimero/ETS warten nach
// A_Restart, bis das Geraet die Verbindung abbaut.
static void lib_restart(void)
{
    if (connected) send_obj_value(T_DISCONNECT);
    while(tx_nextsend!=tx_nextwrite);   // Sendepuffer leer (gesendet oder 4 Versuche)
    while(fb_state!=0);
    AUXR1|=0x08;                        // Software Reset
}

void process_tel(void)
{
    unsigned char tpdu, apdu;
    unsigned char ab,n;

    tel_arrived=0;
    tpdu=telegramm[6]&0xC3;
    apdu=telegramm[7];

    // Broadcast,
    if(telegramm[3]==0 && telegramm[4]==0) {    // nur wenn wenn Zieladresse = 0
        if(status60 & 0x01) {                   // und nur im prog mode
            if(tpdu==BROADCAST_PDU_SET_PA_REQ && apdu==SET_PHYSADDR_REQUEST) //set_pa();    // 00000000 11000000
            //void set_pa(void)
            {
                while(fb_state!=0);     // warten falls noch gesendet wird
                EA=0;
                FMCON=0x00;             // load command, leert das pageregister
                FMADRH=EEPROM_ADDR_H;   // 0x1D bei 922;
                FMADRL=ADDRTAB+1;
                FMDATA=telegramm[8];
                FMDATA=telegramm[9];    // naechstes Byte, da autoinkrement
                FMCON=0x68;             // write command, schreibt pageregister ins flash und versetzt CPU in idle fuer 4ms
                EA=1;
            }





            if(tpdu==BROADCAST_PDU_READ_PA && apdu==READ_PHYSADDR_REQUEST) send_obj_value(READ_PHYSADDR_RESPONSE);  // 00000001 00000000
        }
    }

    else {  // Unicast oder Multiccast
        if((telegramm[5]&0x80)==0x00) { // Destination Adress Flag Bit 7, 0=phys. Adr., 1=Gruppenadr.
            if(telegramm[3]==eeprom[ADDRTAB+1] && telegramm[4]==eeprom[ADDRTAB+2]) {    // nur wenn es die eigene phys. Adr. ist
                // Transportschicht verbindungsorientiert, Style 3 (KNX 3/3/4 5.4.3)
                __bit partner;
                unsigned char seq;

                partner=(connected && conh==telegramm[1] && conl==telegramm[2]);
                seq=telegramm[6]&0x3C;      // Folgenummer
                if (partner) connected_timeout=0;   // Verbindungs-Timeout neu starten

                if (tpdu & 0x80) {          // Steuer-PDU
                    switch (tpdu) {
                    case CONNECT_PDU:       // 10000000 xxxxxxxx
                        if(!connected) {    // A1
                            connected=1;
                            wait_tack=0;
                            conh=telegramm[1];  // phys. Adresse des Verbindungspartners
                            conl=telegramm[2];
                            pcount=0;           // Folgenummern zuruecksetzen
                            seq_rcv=0;
                            connected_timeout=0;
                        }
                        else if (!partner) {    // E01: fremder Verbindungswunsch -> A10
                            disc_h=telegramm[1];
                            disc_l=telegramm[2];
                            send_obj_value(T_DISCONNECT_OTHER);
                        }
                        break;                  // E00 (gleicher Partner): A0

                    case DISCONNECT_PDU:    // 10000001 xxxxxxxx
                        if (partner) {          // A5: nur vom Verbindungspartner, keine Antwort
                            connected=0;
                            wait_tack=0;
#ifdef LIB_SENDGA_TABLE
                            init_send_gapos();  // Assoziationstabelle koennte neu programmiert sein
#endif
                        }
                        break;

                    case ACK_PDU:           // 11ssss10: T_ACK
                        if (partner && wait_tack) {
                            if (seq==pcount) {  // E08: A8
                                wait_tack=0;
                                pcount=(pcount+4)&0x3C;
                            }
                            else tl_disconnect();   // E09 in OPEN_WAIT: A6
                        }
                        break;

                    case NACK_PDU:          // 11ssss11: T_NAK
                        if (partner && seq==pcount) {
                            if (wait_tack && tl_rep<3) {    // E12 in OPEN_WAIT: A9
                                tl_rep++;
                                tl_ack_timer=0;
                                send_obj_value(tl_last_resp);
                            }
                            else tl_disconnect();   // E12 in OPEN_IDLE, E13: A6
                        }
                        break;
                    }
                }
                else if (tpdu & 0x40) {     // T_Data_Connected
                    if (partner) {          // E07 (fremder Absender) und CLOSED: A0
                        senders_pcount=seq;
                        ab=(seq_rcv-4)&0x3C;
                        send_obj_value((seq==seq_rcv || seq==ab) ? NCD_ACK : NCD_NAK);  // E04/E05: A2/A3, E06: A4
                        if (seq==seq_rcv) { // E04: A2
                            seq_rcv=(seq_rcv+4)&0x3C;

                            switch (tpdu) { // Anwendungsschicht
#ifdef ADC_RESPONSE
                            case DATA_PDU_ADC_READ:
                                mem_adrh = telegramm[7];    // Remember ADC Channel, reuse mem_adrh to save ram
                                mem_adrl = telegramm[8];    // Remember sample count
                                tl_send(READ_ADC_RESPONSE);
                                break;
#endif

                            case DATA_PDU_MEMORY_OPERATIONS:
                                ab=telegramm[7]&0x3F;       // Anzahl Bytes (6 Bit)
                                apdu &= 0xC0;               // APCI-Rest
                                if(apdu==WRITE_MEMORY_REQUEST) {    // 01pppp10 10nnnnnn
                                    if ((unsigned char)(ab+3) > (telegramm[5]&0x0F)) ab=0;  // mehr Bytes angegeben als im Telegramm: nichts schreiben
                                    if (telegramm[8]>1) ab=0;  // nur 0x00xx (status60) und 0x01xx (EEPROM), sonst wuerde WRITE_BYTE in die Seite 0x1Cxx (Code) schreiben

                                    while(fb_state!=0);         // warten falls noch gesendet wird

                                    EA=0;
                                    START_WRITECYCLE;           // load command, leert das pageregister
                                    for(n=0;n<ab;n++) {
                                        unsigned char adr=telegramm[9]+n;
                                        if(telegramm[8]==0)
                                        {
                                            if(adr==0x60) status60=telegramm[10+n];
                                        }
                                    #ifdef LOCK_VD_VERSION      // Lock Firmware to specified VD Version
                                        #warning VD Version Lock is active!
                                        else if ( (telegramm[9]+n) == 0x00 || (telegramm[9]+n) >0x07 )  // Manufacturer & Device ID sperren
                                    #elif defined LOCK_DEVICE_ID       // Device Lock option
                                        #warning Device Lock Option is active!
                                        else if ( (telegramm[9]+n) == 0x00 || (telegramm[9]+n) >0x06 )  // Manufacturer & Device ID sperren
                                    #else
                                        else
                                    #endif
                                        WRITE_BYTE(telegramm[8],adr,telegramm[n+10]);

                                        if (((adr&0x3F)==0x3F) && (unsigned char)(n+1)!=ab) {     // Ende des 64-Byte Pageregisters, also zwischendurch flashen
                                            STOP_WRITECYCLE;    // write command, schreibt pageregister ins flash und versetzt CPU in idle fuer 4ms
                                            START_WRITECYCLE;   // load command, leert das pageregister
                                        }
                                    }
                                    STOP_WRITECYCLE;            // write command, schreibt pageregister ins flash und versetzt CPU in idle fuer 4ms
                                    EA=1;
                                }
                                if(apdu==READ_MEMORY_REQUEST) {     // 01pppp10 00nnnnnn
                                    if (ab>12 || telegramm[8]>1) ab=0;  // zu viel oder Adresse nicht lesbar: Antwort mit Anzahl 0
                                    mem_length=ab;              // Anzahl Bytes fuer spaeteres(!) memory Auslesen
                                    mem_adrh = telegramm[8];    // Adresse
                                    mem_adrl = telegramm[9];
                                    tl_send(READ_MEMORY_RESPONSE);
                                }
                                break;

                            case DATA_PDU_MISC_OPERATIONS:
                                if(apdu==RESTART_REQUEST) {     // 01pppp11 10000000: erst T_ACK senden, dann Reset
                                    lib_restart();
                                }
                                if((apdu&0xC0)==READ_MASK_VERSION_REQUEST) {    // 01pppp11 00dddddd: A_DeviceDescriptor_Read
                                    desc_unsup=(apdu!=0);   // nur Typ 0 (Maskenversion)
                                    tl_send(READ_MASK_VERSION_RESPONSE);
                                }
                                break;
                            }                   // andere Dienste: nur T_ACK
                        }
                    }
                }
                else if (tpdu==0x03 && apdu==RESTART_REQUEST) { // A_Restart verbindungslos (T_Data_Individual)
                    lib_restart();
                }
            }
        }

        // Multicast, wenn Zieladresse Gruppenadresse ist
        else if(tpdu==GROUP_PDU){

            unsigned char objno, objflags, gapos, atp, assmax, asspos;

            // Gruppenadressposition aus Gruppenadresse bestimmen
            gapos = gapos_in_gat(telegramm[3], telegramm[4]);

            if (gapos != 0xFF)
            {
                atp = eeprom[ASSOCTABPTR];      // Association Table Pointer
                assmax = atp + ee(atp) * 2; // Erster Eintrag = Anzahl Eintraege

                // Schleife ueber alle Eintraege in der Ass-Table, denn es koennten mehrere Objekte
                // der gleichen Gruppenadresse zugeordnet sein.
                for (asspos = atp + 1; asspos < assmax; asspos+=2)
                {
                    // Erste GA-Position aus ASS Tabelle lesen
                    // Wenn Positionsnummer uebereinstimmt dann behandeln
                    if (gapos == ee(asspos))
                    {
                        objno = ee(asspos + 1);      // Objektnummer
                        objflags = read_objflags(objno); // Objekt Flags lesen

                        // Objektwerte schreiben (zB. EISx)     00000000 10xxxxxx
                        if((apdu&0xC0)==WRITE_GROUP)
                        {
                            // Wenn Kommunikation zulaessig (Bit 2 = communication enable) und
                            // Schreiben zulaessig (Bit 4 = write enable) dann behandeln wir
                            // das Telegramm
                            if ((objflags & 0x14) == 0x14)
                                write_value_req(objno);
                        }
                        if(apdu==READ_GROUP_REQUEST)
                        {
                            if ((objflags & 0x0C) == 0x0C)
                                read_value_req(objno);  // Objektwert lesen und read_value_response senden  00000000 00000000
                            break;
                        }
                    }
                }
            }
        }
    }
}





/*
void write_memory(void)
{
    unsigned char ab,n;
  if(telegramm[8]){
    ab=telegramm[7]&0x0F;       // Anzahl Bytes

    while(fb_state!=0);         // warten falls noch gesendet wird

    EA=0;
    START_WRITECYCLE;           // load command, leert das pageregister
    for(n=0;n<ab;n++) {
        if(telegramm[8]==0 && (telegramm[9]+n)==0x60) status60=telegramm[10+n];
        else WRITE_BYTE(telegramm[8],telegramm[9]+n,telegramm[n+10]);

        if ((((telegramm[9]+n)&0x3F)==0x3F) && n!=(ab-1)) {     // Ende des 64-Byte Pageregisters, also zwischendurch flashen
            STOP_WRITECYCLE;    // write command, schreibt pageregister ins flash und versetzt CPU in idle fuer 4ms
            START_WRITECYCLE;   // load command, leert das pageregister
        }
    }
    STOP_WRITECYCLE;            // write command, schreibt pageregister ins flash und versetzt CPU in idle fuer 4ms
    EA=1;
  }
}
*/

/*
void set_pa(void)
{
    while(fb_state!=0);     // warten falls noch gesendet wird
    EA=0;
    FMCON=0x00;             // load command, leert das pageregister
    FMADRH=EEPROM_ADDR_H;   // 0x1D bei 922;
    FMADRL=ADDRTAB+1;
    FMDATA=telegramm[8];
    FMDATA=telegramm[9];    // naechstes Byte, da autoinkrement
    FMCON=0x68;             // write command, schreibt pageregister ins flash und versetzt CPU in idle fuer 4ms
    EA=1;
}
*/



unsigned char ee(unsigned char adr) __reentrant
{
    return eeprom[adr];
}

unsigned char read_objtype(unsigned char objno)
{
    return(ee(eeprom[COMMSTABPTR]+4+objno+objno+objno));
}

unsigned char read_objflags(unsigned char objno)
{
//  return(eeprom[eeprom[COMMSTABPTR]+3+3*objno]);
    return(ee(eeprom[COMMSTABPTR]+3+objno+objno+objno));
}



#if OBSOLETE_CODE
unsigned char find_first_objno(unsigned char gah, unsigned char gal)
{
    unsigned char gaposgat, gaposass, atp, assmax, n, objno, asspos;

    objno=0xFF;
    gaposgat=gapos_in_gat(gah,gal);

    atp=eeprom[ASSOCTABPTR];    // Pointer auf Assoziationstabelle
    assmax=ee(atp);         // Anzahl Assoziationen
    if (gaposgat!=0xFF) {       // falls Gruppenadresse nicht vorhanden
        n=0;
        asspos=atp+1;
        while(n<assmax) {       // Schleife ueber Assoziationstabelle
            gaposass=ee(asspos);
            if(gaposgat==gaposass) {
                objno=ee(asspos+1);
                n=assmax;
            }
            n++;
            asspos+=2;
        }
    }
    return (objno);
}
#endif





void restart_hw(void)
{
    DIVM=0;         // Taktferquenz nicht teilen -> volles Tempo

    P1M1=0x14;      // Port 1 auf quasi-bidirektional,
    P1M2=0x4C;      // ausser P1.2(T0 als PWM Ausgang)=open-drain,
                    // P1.3 open drain (muss sein),
                    // P1.4(INT1)=Input only, P1.6(FBOUTC) push-pull

    FBOUTC=0;       // Bus-Ausgang auf low

    TMOD=0x21;      // Timer 0 als 16-Bit Timer, Timer 1 als 8 Bit autoreload
    TAMOD=0x00;
    TR0=0;          // Timer 0 (zur Verwendung in app) zunaechst stoppen
    TR1=0;          // Timer 1 (Empfangs-Timer, nicht in app verwenden!) zunaechst stoppen
    TH1=128;        // Timer 1 auf 104us/3
    TL1=128;
    TF1=0;

//  RTC gehoert in die restart_app !!
//  RTCH=0x0E;      // Real Time Clock auf 65ms laden
//  RTCL=0xA0;      // (RTC ist ein down-counter mit 128 bit prescaler und osc-clock)
//  RTCCON=0x61;    // ... und starten

    interrupted=0;  // wird durch die interrupt-routine auf 1 gesetzt
    IEN0=0x80;      // mit 0x80 sind die unten auskommentierten erschlagen.
    IEN1=0x00;

//  ET1=0;          // Interrupt von Timer 1 sperren
//  EX0=0;          // Externen Interrupt 0 sperren
//  EX1=0;          // Externen Interrupt 1 sperren
//  EA=1;           // Interrupts prinzipiell freigeben

    IP0=0x04;       // höchste Priorität fuer ext1
    IP0H=0x0C;
    IT1=1;          // Interrupt 1 flankengetriggert=1

    status60=0x2E;  // Status-Byte (steht normal im userram an 0x60)

    ack=0;          // ack und nack flag zurücksetzen
    nack=0;
    send_ack=0;
    send_nack=0;
    tel_arrived=0;  // kein Telegramm empfangen
    tx_nextwrite=0; // Zeiger auf naechste zu schreibende Objektnr. in tx_buffer
    tx_nextsend=0;  // Zeiger auf naechste zu sendende Objektnr. in tx_buffer
    pcount=0;       // Paketzaehler initialisieren
    connected=0;    // keine Verbindung
    wait_tack=0;
#ifdef LIB_SENDGA_TABLE
    init_send_gapos();
#endif
    init_rx();      // Empfang initialisieren
}


#ifdef LIB_SENDGA_TABLE
// Sende-GA je Objekt aus der Assoziationstabelle bestimmen: die erste Zuordnung
// eines Objekts ist seine Sende-Adresse. Rueckwaerts laufen, damit die erste gewinnt.
void init_send_gapos(void)
{
    unsigned char p, i, objno;

    for (i=0;i<32;i++) send_gapos[i]=0xFE;
    p=eeprom[ASSOCTABPTR];
    i=ee(p);                        // Anzahl Eintraege
    if (i==0xFF) return;            // nicht programmiert
    p+=i+i+1;                       // hinter letzten Eintrag
    while (i--) {
        p-=2;                       // Eintrag: GA-Position, Objektnummer
        objno=ee(p+1);
        if (objno<32) send_gapos[objno]=ee(p);
    }
}
#endif
