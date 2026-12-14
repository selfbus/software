/*
 *      __________  ________________  __  _______
 *     / ____/ __ \/ ____/ ____/ __ )/ / / / ___/
 *    / /_  / /_/ / __/ / __/ / __  / / / /\__ \
 *   / __/ / _, _/ /___/ /___/ /_/ / /_/ /___/ /
 *  /_/   /_/ |_/_____/_____/_____/\____//____/
 *
 *  Copyright (c) 2008 Andreas Krebs <kubi@krebsworld.de>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 2 as
 *  published by the Free Software Foundation.
 *
 */



#include "fb_app_in8.h"
#include "../com/fb_rs232.h"

#ifdef IN8_2TE
#include "spi.h"
#endif

//unsigned char prot_timer;
unsigned char portbuffer,p0h;
unsigned int objstate;		// Zwischenspeicher der Objektzustände x.1 (Bit 0-7) und x.2 (Bit 8-15)
unsigned char blocked;			//zwischenspeicherung der Sperren
unsigned char timer_base,timer_state;			// Timer für Schaltverzögerungen, wird alle 130ms hochgezählt
unsigned int timer;
__idata unsigned char timerbase[TIMERANZ];// Speicherplatz für die Zeitbasis
__idata unsigned char timercnt[TIMERANZ];// speicherplatz für den timercounter und 1 status bit
__idata unsigned char timerstate[TIMERANZ];//
unsigned char pinnoX4,para_adr,pinno;
unsigned char para_value;
//unsigned char __at 0x08 objectvalue_zl[2];
unsigned char __at (0x08) objectvalue_l[8];
unsigned char __at (0x10)	objectvalue_h[8];
unsigned char __at (0x18) Sperre;
unsigned int  __at (0x19) zaehlervalue[2];
unsigned char __at (0x1E) schrittzaehler[2];//
__bit objval=0,jobj=0;
__bit st_Flanke=0;

__code const unsigned char objmask[8]={0x01,0x03,0x07,0x0F,0x1F,0x3F,0x7F,0xFF};

unsigned char get_func(unsigned char n)
{
	unsigned char v=ee(0xCE+(n>>1));
	if (n&0x01) v>>=4;
	return v&0x0F;
}

unsigned char get_base(unsigned char adr, unsigned char n)
{
	unsigned char v=ee(adr+((n+1)>>1));
	if (!(n&0x01)) v>>=4;
	return v&0x0F;
}

unsigned char pin_changed(unsigned char pin_no)	// 0: Pegel nicht stabil (Prellen), nichts verarbeitet
{
//	long duration=1;		// falls seitens ETS falsch programmiert 8ms default
#ifdef zaehler
	unsigned int maxzaehler;
#endif
	unsigned char tmp;
	unsigned char objoffset=8;
	unsigned char typ=0;
	unsigned char n;
	para_value=0;

	pinno=pin_no;
	pinnoX4=pinno*4;
	para_adr=0xD5+(pinnoX4);
	n;

	if (debounce(pinno))			// Entprellzeit abwarten und prüfen
  {
	timer_base=get_base(0xF6,pinno);
	tmp=bitmask_1[pinno];
	st_Flanke=(p0h & tmp) && !(portbuffer & tmp);
	timer_state=timerstate[pinno];
	switch (get_func(pinno))	// Funktion des Eingangs
    {
    case 0x01:				// Funktion Schalten
    	schalten(st_Flanke,pinno);			// Flanke Eingang x.1

#ifdef zykls	// mit zyklisch senden Eingang normal behandeln
		schalten(st_Flanke,pinno+8);		// Flanke Eingang x.2

#else			// ohne zyklisch senden dafür 2. schaltebene
        tmp=(ee(para_adr)&0x0C);//0xD5/ bit 2-3 zykl senden aktiv 2. Schaltebene
		if ((tmp==0x04 && st_Flanke==1)||(tmp==0x08 && st_Flanke==0)){
        	 timercnt[pinno]= ee(para_adr+1)+ 0x80;//0xD6 Faktor Dauer )
         	 timerbase[pinno]=0;
         	 timer_state = 0x20|st_Flanke;//speichern des portzustandes
         }
         else {// kein zyklsenden, bzw loslassen
         			timercnt[pinno]=0;
         			schalten(st_Flanke,pinno+8);		// Flanke Eingang x.2
         }
#endif
     break;
      case 0x02:				// Funktion Dimmen
    		/***********************
    		 * Funktion Dimmen
    		 ***********************/
#ifdef dimmer
         if (st_Flanke){// Taster gedrueckt -> schauen wie lange gehalten
  			timercnt[pinno]=0x80+(ee(0xD7+(pinnoX4))&0x7F);	// Faktor/Dauer
			timerbase[pinno]=timer_base;

   			objval=(read_obj_value(pinno+8)>>3)&0x01;
  			switch (ee(para_adr)&0x70) {
  			case 0x00:	// UM Dimmen
  				objval = !objval;	// Dimmrichtung ändern
  				break;
  			case 0x10:				// zweiflaechen heller parametriert
  			case 0x30:
  				objval=1;
  				break;
  			default:
  			//case 0x20:			// zweiflaechen dunkler parametriert
  			//case 0x40:
  				objval=0;
  			}
  			// Dimmen: Bit 3 Richtung (1=heller), Bit 0-2 Schrittweite aus Parameter
  			timer_state=0x40;
  			tmp=ee(para_adr+0x01);
  			if(objval){	// heller: Schrittweite in Bit 3-5
  				tmp>>=3;
  				timer_state=0x48;
  			}
  			timer_state|=tmp&0x07;
          }
  		else {		// Taster losgelassen
  			if ((timer_state & 0x50)== 0x40) {		// wenn delaytimer noch laeuft, dann Schalten, also EIS1 telegramm senden
  	//		if (timercnt[pinno]>0x80) {		// wenn delaytimer noch laeuft, dann Schalten, also EIS1 telegramm senden
  		  				objval = read_obj_value(pinno);
  				switch (ee(para_adr)&0x70) {//Bedienkonzept angucken
  				case 0x10:	// zweiflaechen ein
  					objval=1;
  					break;
  				case 0x20:	// zweiflaechen aus
  					objval=0;
  					break;
  				default:
  			//	case 0x00:	// UM Einflaeche
  			//	case 0x30:	// UM-heller
  			//	case 0x40:	// UM-dunkler
  					objval = !objval;
  				}
  				write_send(pinno,objval);
  				timercnt[pinno]=0;
  			}
  			else {	// Timer schon abgelaufen (also dimmen), dann beim loslassen stop-telegramm senden
  				tmp=read_obj_value(pinno+8);
  				if (ee(0xD5+(pinnoX4)) & 0x08) {	// ... natuerlich nur wenn parameter dementsprechend
  					write_send(pinno+8, tmp & 0x08);		// Stop Telegramm
  				}
  				else write_obj_value(pinno+8,tmp & 0x08);	// auch wenn Stopp Telegramm nicht gesendet wird, Objektwert auf 0 setzen
				timer_state=0;
				timercnt[pinno]=0;
  			}

  		}
#endif
        break;

        case 0x03:				//Funktion Jalousie
        	/****************************
        	 * Funktion Jalousie
        	 ****************************/
        	n=0xD8+(pinno*4);
			tmp=ee(n)&0x30;//Jalofunktion holen: 0x10 auf, 0x20 ab, 0x30 UM
			if (!tmp) break;	// keine Funktion
			if (tmp==0x30) jobj=read_obj_value(pinno+8)^0x01;//neues Jaloobj invers zum langzeit
			else if (tmp) jobj=(tmp==0x20);
			if (st_Flanke){// Taster gedrueckt -> schauen wie lange gehalten
            	if(ee(n)& 0x08){	//wenn Bedienkonzept lang-kurz ()
            		//timerbase[pinno]=0;
            		timer_state = jobj+0x80;
            		timercnt[pinno]=0x80;//langzeit in delay_timer SOFORT ausführen
            	}
            	else{								//wenn Bedienkonzept kurz-lang-kurz
	            	write_send( pinno, jobj);	// Kurzzeit telegramm immer bei Drücken senden
	    			timercnt[pinno]=0x80+ee(0xD6+(pinno*4));//Faktor Dauer )
	    			timerbase[pinno]=timer_base;
	    			// Zeit zwischen kurz und langzeit)
	     			//
	    			timer_state = jobj+0x80;
	            }// ende Bedienkonzept lang-kurz-lang
            }//ende steigende Flanke
    		else {	// Taster losgelassen
  			if (timer_state & 0x10) write_send( pinno, jobj);	// wenn delaytimer noch laueft und in T2 ist, dann kurzzeit telegramm senden
    			else timercnt[pinno]=0;	// T2 bereits abgelaufen
    		}
        break;

#ifdef wertgeber
    	/**********************************************************
    	 * Funktion Wertgeber Dimmen,Temparatur,Helligkeit
    	 **********************************************************/

        case 0x04:// Dimmwertgeber
        	para_value=0xFF;
        	typ=0x01;
        	objoffset=0;//läuft absichtlich in den nächsten case
        case 0x07:// Temperaturwertgeber
         	//para_value=para_value |0x1F; <--wird in Helligkeitswertgeber eh nochmal erledigt!
         	typ=typ|0x02;//kein objoffset zugewiesen,d.h. 8,da mit 8 initialisiert
        case 0x08:// Helligkeitswertgeber,
        	para_value=para_value |0x3F;	// Temperatur 0..40, Helligkeit 0..30
        	typ=typ|0x04;//kein objoffset zugewiesen,d.h. 8,da mit 8 initialisiert
        	n=0xD5+(pinno*4);
        	tmp=0;//in tmp steigend fallend reaktion
        	if (ee(n)&0x04) tmp=1;
        	if (ee(n+1)&0x80) tmp|=2;
        	if (st_Flanke) tmp=(tmp&0x01)?2:0;	// gedrueckt: Wert n+2 falls steigend aktiv
        	else tmp=(tmp&0x02)?3:0;		// losgelassen: Wert n+3 falls fallend aktiv
        	if (tmp) write_send( pinno+objoffset, eis5conversion(ee(n+tmp)& para_value,typ));	//wert senden
         break;

         case 0x06:	// Lichtszenennebenstelle mit Speicherfunktion
        	 if (st_Flanke==!(ee(para_adr)&0x0C)) {	// betaetigt (Schliesser: steigend, Oeffner: fallend)
        		 timercnt[pinno]=0x80+(ee(para_adr+1)&0x7F);	// Zeit fuer langen Druck
        		 timerbase[pinno]=timer_base;
        		 timer_state=0x24;
        	 }
        	 else if (timer_state==0x24) {	// losgelassen: kurz = Szene abrufen, lang = Szene speichern (Bit 7)
        		 tmp=ee(para_adr+2)&0x7F;
        		 if (timercnt[pinno]==0x80) tmp|=0x80;	// Zeit fuer langen Druck abgelaufen
        		 timercnt[pinno]=0;
        		 timer_state=0;
        		 write_send(pinno,tmp);
        	 }
         break;

         case 0x05:
    	/*******************************************
    	 * Funktion Wertgeber Lichtszenen
    	 *******************************************/
        	 n=0xD5+(pinno*4);
        	 para_value=ee(n) & 0x0C;

		if (st_Flanke) tmp=(para_value!=0x04)?2:0;
		else tmp=(para_value>=0x04)?3:0;
		if (tmp) write_send( pinno,ee(n+tmp)&0x7F );	// Lichtszenennummer senden

        break;
#endif


#ifdef zaehler
         case 0x09:
        	/*******************************************
        	 * Funktion Impulszaehler
        	 *******************************************/
        	n=ee(0xD5+(pinno*4));// Parameter Flanke für Zählimpuls
        	if (pinno<=1){// pinno 0-1 Zähleingnag
        		if ((n&0x01 && st_Flanke)||(n&0x02 && !st_Flanke)){
        			{ __data unsigned int *zp=&zaehlervalue[pinno]; EA=0; if (++(*zp)==0) *zp=0xFFFF; EA=1; }
        		}
        	}
        	else{ //pinno also grösser 1, bei Impulszähler hier die Syncron eingänge
        		n=ee(0xD5+((pinno-2)*4));// Parameter Flanke für Zählimpuls
        		if ((n&0x04 && st_Flanke)||(n&0x08 && !st_Flanke)){
        			tmp=(pinno==2)?0:1;	// Sync-Eingang 3 gehoert zu Zaehler 1, Eingang 4 zu Zaehler 2
        			zset(tmp,0);
        			timercnt[tmp]=ee(0xD6+(tmp<<2))|0x80;	// Torzeit des jeweiligen Zaehlers (Zaehler 2 nutzte faelschlich 0xD6)
        			timerbase[tmp]=get_base(0xF6,tmp)|0x80;
        		}
        		n = n & 0xF0;
        		tmp=0;
        		if (st_Flanke){// telegramme bei synceingang
        			if(n==0x40||n==0x60)tmp=0x11;
        			if(n==0x80||n==0x90)tmp=0x10;
        			if(n==0xC0||n==0xF0)tmp=0x12;
        		}
        		else {			// fallende flanke
        			if(n==0x10||n==0x90)tmp=0x11;
        			if(n==0x20||n==0x60)tmp=0x10;
        			if(n==0x30||n==0xF0)tmp=0x12;
        		}
        		if (tmp==0x12)tmp= (read_obj_value(pinno)^0x01)|0x10;
        		if(tmp)write_send(pinno,tmp&0x01);
        	}
        	break;
        case 10:// ### Schaltzähler ###
        	n=ee(0xD5+(pinno*4));// Parameter Flanke für Zählimpuls
            	if (pinno<=1 && ((n&0x01 && st_Flanke)||(n&0x02 && !st_Flanke))){	// nur 2 Zaehlerspeicher vorhanden
            		EA=0;
            		zaehlervalue[pinno]++;// zählwert erhöhen
            		EA=1;
            		schrittzaehler[pinno]++;// schrittzähler erhöhen
            		maxzaehler=(ee(para_adr +2)<<8) +ee(para_adr+3);
            		tmp=0;
            		if (zaehlervalue[pinno]>=maxzaehler){// wenn zählwert erreicht
            			tmp=(n>>6);// parameter für ausgange 1Bit
            			if (tmp==0x03)tmp= (read_obj_value(pinno)^0x01);//UM
                		if (tmp==0x02)tmp=0;// AUS
            			if (n&0xC0) write_send(pinno,tmp);// 1Bit objekt senden (0 = kein Telegramm)
            			send_wait(pinno+8);//16Bit objekt senden
                		schrittzaehler[pinno]=0;// reset schritt
                		while(TR1);
                		zset(pinno,0);// reset Zähler
                	}
                	if(schrittzaehler[pinno]>=ee(para_adr+1)){// wenn schrittzählerwert erreicht
            			send_wait(pinno+8);// 16Bit objekt senden
                		schrittzaehler[pinno]=0;		// reset schrittzähler
                	}
            	}

        	break;
        default:
        break;
#endif
    }
	timerstate[pinno]=timer_state;
  }// end if (debounce)...
  else return 0;
  return 1;
}






#ifdef wertgeber
int eis5conversion(unsigned char zahl,unsigned char Typ)
{
	unsigned char exp=0;
	unsigned int wert;
	if (Typ==7) return zahl;	// Dimmwert (EIS6, keine Fliesskomma)
	if (Typ==4){// Helligkeitwert: kleinster Wert 50 lux*100=5000 ==> 5000/8 (exp=3)
		exp=3;
		wert=625;
	}
	else wert=100;	// Temperaturwert, kleinster Wert 1, groesster 31
	wert*=zahl;
	while (wert > 2047){//solange Mantisse groesser 11 Bit
		wert=wert>>1;// Mantisse /2
		exp++;// und exponent um 1 erhoehen (ist ein 2^exp)
	}
	return (wert+((unsigned int)exp<<11));
}
#endif

/**
* zaehlt alle 130ms die Variable Timer hoch und prueft records
*
* \param void
* @return void
*/
void delay_timer(void)
{
	unsigned char  m,objno,n;
	unsigned int timerflags;
	__bit jobj=0;


//	SET_RTC(65)// timer auf die hälfte der kleinsten basis setzen
	RTCCON=0x60;		// RTC anhalten und Flag löschen
	RTCH=0x0E;			// reload Real Time Clock
	RTCL=0xA0;			// auf 65ms
	RTCCON=0x61;//	START_RTC	// RTC starten
	timer++;
	timerflags = timer&(~(timer-1));// flanke generieren
	for(n=0;n<16;n++){
		if(timerflags & 0x0001){// positive flags erzeugen und schieben
			for(m=0;m<TIMERANZ;m++){// die timer der reihe nach checken und dec wenn laufen
				if ((timerbase[m]& 0x0F)==n){// wenn die base mit der gespeicherten base übereinstimmt
					if (timercnt[m]>0x80){// wenn der counter läuft...
						timercnt[m]=timercnt[m]-1;// den timer[m]decrementieren
					}// end if (timercnt...
				}//end if(timerbase...
			}// end  for(m..
		}// end if timer...
		timerflags = timerflags>>1;
	}//end for (n=...

	for(objno=0;objno<8;objno++) {
		timer_state=timerstate[objno];
		if(timercnt[objno]==0x80) {

#ifndef zykls
			if ((timer_state & 0x24)==0x20){	// 2. Schaltebene (0x24 = Lichtszene, wartet auf Loslassen)

					schalten(timer_state & 0x01,objno+8);
					jobj=read_obj_value(objno+8);
		/*			if(timerbase[objno]<15){
						schalten(jobj,objno+8);
					}
		*/			//timercnt[objno]=(ee(0xD6+(objno*4))&0x7F)+0x80;
					//schalten(timer_state & 0x01,objno+8);
					//timerbase[objno]=0;
					timercnt[objno]=0;
					//timerstate=0;
			}
#endif
			if (timer_state & 0x80) { // 0x80, 0x81 für langzeit telegramm senden
						write_send( objno+8, timer_state & 0x01);	// Langzeit Telegramm senden
						// *** delay record neu laden für Dauer Lamellenverstellung ***

		    			m = ee(0xD7+(objno*4));	// Faktor Dauer	Lamelle	T2
		    			if (m > 3){// wenn lamellenverstellzeit >3 dann zeit sichern und kurztele zwecks stop
		    				//d.h. bei minimum nach ETS Faktor=3 T2 ist abgeschaltet->kein stop
		    				//damit kann Jalousie als schalter mit 2 schaltebenen verwendung finden

		    				timerbase[objno]= get_base(0xFA,objno);
		    				jobj=read_obj_value(objno+8);
		    				timerstate[objno]= jobj|0x10; // 0x10,0x11 fuer ende T2 (lamellenvestellzeit)
		    				timercnt[objno]= m + 0x80;
		    			}
						else timercnt[objno]=0;
		    			//timerbase[objno]=0;
			}
			switch (timer_state & 0x50){
			case 0x10:
						timerstate[objno]=0; // wenn T2 abgelaufen dann nichts mehr machen
			break;
#ifdef dimmer
			case 0x40:	// 0x4x: Langdruck erkannt, Dimmen starten
						timerstate[objno]|=0x10;
						timerbase[objno]=get_base(0xFA,objno)&0x0F;	//Basis Tele wdg
						write_obj_value(objno+8, timer_state);
						// weiter wie Wiederholung: Telegramm senden, Wiederholtimer setzen
			case 0x50: // 0x50 Dimmer telegramm wiederholung
						m=0;
						if (ee(0xD5+(objno*4))&0x04) m=ee(0xD8+(objno*4))&0x7F;	// Telegrammwiederholung JA: Faktor (Bit 7 = Buswiederkehr)
						timercnt[objno] = m ? (m|0x80) : 0;	// Faktor 0: nicht wiederholen (sonst alle 65ms)
						send_wait(objno+8);
			break;
#endif
			default:
			break;
			}
#ifdef zaehler
			if(timer_state==0 && (timerbase[objno]& 0x80)==0x80){//Impulszähler
        			timercnt[objno]=ee(0xD6+(objno)*4)|0x80;//Torzeit setzen;Löschung anfordern
        			timerbase[objno]=get_base(0xF6,objno)|0xC0;
        			send_obj_value(objno+8);
			}
#endif
		}// end if(timercnt...
	} // end for(objno...

}


void schalten(__bit risefall, unsigned char pinno)	// Schaltbefehl senden
{
	unsigned char func,sendval=0;

		func=ee(0xD7+(pinno & 0x07)*4); //0xD7
		if (pinno>=8)func=func>>4;			// wenn 2. Schaltobjekt dann obere 4 bit
		if (risefall) func=(func>>2);		// Funktion bei steigender Flanke obere 2 bit
		func=func&0x03;					// Funktion maskieren
		if (func!=0)
		{
			if (func==0x03) sendval=read_obj_value(pinno) ^0x01;  //UM
			else sendval = func & 0x01;	// EIN   AUS
			write_send(pinno,sendval);
		}

}





unsigned char debounce(unsigned char pinno)	// Entprellzeit abwarten und prüfen !!
{
  unsigned char debtime,n,w;//,ret;//,port_help;
  debtime=eeprom[DEBTIME];			// Entprellzeit in 0,5ms Schritten
  if (debtime>0) {
	  for(n=0;n<debtime;n++){
	  	for(w=112;w>0;w--);
	  	}// delay ca. 4,5µs
  }

#ifndef IN8_2TE
  return ((~(P0^p0h))& bitmask_1[pinno]);//ret=1;

#else
  return ((~(spi_in_out()^p0h))& bitmask_1[pinno]);//ret=1;

#endif

}



void write_value_req(unsigned char objno)		// Objekt-Wert setzen gemäß empfangenem EIS Telegramms
{
	unsigned char para_value,tmp;
	unsigned char objtype;
    objtype=read_objtype(objno);
    				if (objno<16) {					// Status der Eingangsobjekte 0-15
#ifdef zaehler
					if (objtype<=8){
						tmp=telegramm[8];
						if (objtype==8) write_obj_value(objno,telegramm[9]+(tmp<<8));
						else write_obj_value(objno,(objtype==7)?tmp:(telegramm[7]& 0x3F)); //bit 6+7 loeschen (0x40,0x80)
					}
#else
    					write_obj_value(objno,telegramm[7]& 0x3F); //bit 6+7 löschen (0x40,0x80)
#endif
    				}
    				else{		//16-23 Sperrobjekte
    					tmp=telegramm[7]& 0x01;
    					if (read_obj_value(objno)^tmp) {// nur wenn sich Objekt geändert hat
	    					write_obj_value(objno,tmp);// objekt sichern
	    					para_value= (ee(0xD5+((objno & 0x07)*4))&0x03);
	    					tmp = tmp ^ ((para_value) & 0x01);//bei 'nicht invertieren' invertieren,weil wir invertiert abfragen :-(
	    					if (para_value){			// wenn eine sperre aktiviert parametriert ist
	    						if(tmp){		//nicht gesperrt(invertierte Abfrage)
	    							blocked=blocked & (0xff-(bitmask_1[objno&0x07]));
	    						}
	    						else {			//gesperrt
	    							blocked=blocked |bitmask_1[objno&0x07];
	    						}
    							sperren(objno&0x07,tmp);//temp=1 bedeutet Freigabe
	    					}//ende if para_value
    					}//ende if read...
    				}//ende if (objno<16)..

}// end function


void sperren (unsigned char obj,unsigned char freigabe)
{
	__bit objval=0;
	//__bit sending ;
	//sending=1;
	unsigned char sendobj=255;//obj=obj & 0x07;
	unsigned char lp=ee(0xD5+(obj*4));
	if (!freigabe) lp>>=2;
	lp&=0x0C;
	switch (get_func(obj)){// Funtion des zugehörigen Eingangs
	case 0x01:// funktion Schalten sperren: Schaltobjekt x.1 und x.2
		if (freigabe) lp=(ee(0xD8+(obj*4))<<2)&0x0C;	// Ende der Sperrung: 0xD8 Bit 1-0
		for (sendobj=obj;sendobj<16;sendobj+=8) {
			switch (lp){
				case 0x04:		//EIN
					objval=1;
				break;
				case 0x08:		//AUS
					objval=0;
				break;
				case 0x0C:	//Beginn: UM, Ende: aktuellen Eingangszustand senden
					if (freigabe) objval= (portbuffer>>obj)& 0x01;
					else objval=read_obj_value(sendobj)^0x01;
				break;
				default:
					return;
			}
			write_send(sendobj,objval);
		}
		return;
	case 0x02:// funktion Dimmer-sperren
#ifdef dimmer
		objval = read_obj_value(obj);
		sendobj=obj;
		if (freigabe){		// Ende Sperre
			if (ee(0xD5+(obj*4))&0x80) objval=0;
			else sendobj=255;
		}
		else{				// Beginn Sperre
			switch (ee(0xD5+(obj*4)+1)& 0xC0) {//Bedienkonzept angucken
			case 0x40:	// zweiflaechen ein
				objval=1;
				break;
			case 0x80:	// zweiflaechen aus
				objval=0;
				break;
			case 0xC0:	// UM-heller
				objval = !objval;
				break;
			default:
			sendobj=255;
			}
		}
		//if (sending) write_send(obj,objval);	// value senden
#endif
	break;
	case 0x03:// Funktion Jalousie - Sperren
		sendobj=obj+8;
		switch (lp){
			case 0x04:		//ab (DPT 1.008: 1=ab)
				objval=1;
			break;
			case 0x08:		//auf
				objval=0;
			break;
			case 0x0c:	//UM
    			objval=read_obj_value(obj+8)^0x01;//neues Jaloobj invers zum langzeit
    		break;
			default:
			sendobj=255;
		}
		//if (sending) write_send(obj+8,objval);
	break;
	}// Ende switch funktion
	if(sendobj<=16){
		write_obj_value(sendobj,objval);
		send_wait(sendobj);
	}

}// End function



/**
* Objektwert lesen wurde angefordert, read_value_response Telegramm zurücksenden
*
*
* @return
*
*/
void read_value_req(unsigned char objno)
{

	send_obj_value(objno+0x40);
}


void send_wait(unsigned char objno)	// Objekt senden, bei vollem Sendepuffer warten statt verwerfen
{
	while(!send_obj_value(objno));
}

void (write_send)(unsigned char objno,unsigned int value){

	write_obj_value(objno,value);
	send_wait(objno);
}


void bus_return(void){
	unsigned char n,senden;
	  //  ++++++++++++    Startverhalten bei Buswiederkehr ++++++++++
	__bit objval=0;
	blocked=0;

	for (n=0;n<8;n++){
		  senden=0;
		  timercnt[n]=0;// alle timer ausschalten
		  objectvalue_l[n]=0;
		  objectvalue_h[n]=0;
		  switch (get_func(n))	// Funktion des objektes
			{
			case 0x01:// schalten
			timerstate[n]=0;
			case 0x03:// Jalousie
		//  case 0x04:// Wertgeber(lichtszene)
				senden=ee(0xD5+(n*4))&0xC0;
				if (senden==0xC0) {
					portbuffer ^= bitmask_1[n];//Bit im portbuffer invertieren, loest eine Flanke aus
					senden=0;
				}
				else objval=(senden==0x40);	// 0x40=EIN, 0x80=AUS, 0=nichts senden
			break;
			case 0x02://dimmen austele
				if(ee(0xD7+(n*4))&0x80){
					objval=0;
					senden=1;
					}
				if(ee(0xD8+(n*4))&0x80){
					objval=1;
					senden=1;
				//ansonsten nichts tun !
				}
			break;
			case 0x09:	// timer für impulszähler starten falls kein sync angeschlossen
				if (n<=1){
					timercnt[n]=0x80;
					timerbase[n]=0x80;
					zaehlervalue[n]=0;
				}
			//break;
	  		}
		if (senden){
			senden=n;
			if (get_func(n)==0x03) senden+=8;	// Jalousie: AUF/AB ueber das Langzeitobjekt
			write_send(senden,objval);
		}
		if((ee(0xD5+(n*4))& 0x03)==2){ //bei invertierter Sperre Sperrobjekt setzen.
			Sperre |= bitmask_1[n];
		}
		else{
			Sperre &= (~bitmask_1[n]);
		}
	  }
}
#ifdef zaehler
void zset(unsigned char i, unsigned int v)	// Zaehlerwert atomar setzen (Interrupt liest ihn beim Senden)
{
	EA=0;
	zaehlervalue[i]=v;
	EA=1;
}

objval_t read_obj_value(unsigned char objno) LIB_REENTRANT
{
	unsigned int objvalue=0;
	unsigned char objtype;
	objtype=read_objtype(objno);

	if (objno <= 15) {	// wenn objno <= anzahl objekte
		if (objtype>=8){// bei 16bit
			if (objno>=8 && objno<=9)objvalue=zaehlervalue[objno&0x01];//objvalue=objvalue<<8;
			else {
				objvalue=objectvalue_h[objno&0x07]<<8;
				objvalue+=(objectvalue_l[objno&0x07]);
			}
		}
		else objvalue = objectvalue_l[objno]&objmask[objtype&0x07];
	}
	else {// also >15
		objvalue=(Sperre>>(objno-16))&0x01;
	}
	return(objvalue);

}



void write_obj_value(unsigned char objno,unsigned int objvalue)
{
	unsigned char objtype;

	objtype=read_objtype(objno);

	if (objno <= 15) {	// wenn objno <= anzahl objekte
		if (objtype>=8){
			//objno &= 0x07;
			if (objno>=8 && objno<=9)zset(objno&0x01,objvalue);
			else{
				objectvalue_h[objno&0x07]=(objvalue>>8);
				objectvalue_l[objno&0x07]=objvalue & 0xFF;
				}
		}
		else 			objectvalue_l[objno]=objvalue & 0xFF;
	}
	else {// also >15
		Sperre &= (0xff-(bitmask_1[objno-16]));
		Sperre |= ((objvalue&0x01)<<(objno-16));
	}
}
#else


objval_t read_obj_value(unsigned char objno) LIB_REENTRANT
{
	unsigned int objvalue=0;
	unsigned char objtype;
	objtype=read_objtype(objno);

	if (objno <= 15) {	// wenn objno <= anzahl objekte
		if (objtype>=8){// bei 16bit
			objvalue=objectvalue_h[objno&0x07]<<8;
			objvalue+=(objectvalue_l[objno&0x07]);//objvalue=objvalue<<8;
		}
		else objvalue = objectvalue_l[objno]&objmask[objtype&0x07];
	}
	else {// also >15
		objvalue=(Sperre>>(objno-16))&0x01;
	}
	return(objvalue);
}



void write_obj_value(unsigned char objno,unsigned int objvalue)
{
	unsigned char objtype;

	objtype=read_objtype(objno);

	if (objno <= 15) {	// wenn objno <= anzahl objekte
		if (objtype>=8){
			objectvalue_h[objno&0x07]=objvalue>>8;
			objno &= 0x07;
		}
		objectvalue_l[objno]=objvalue & 0xFF;

	}
	else {// also >15
		Sperre &= (0xff-(bitmask_1[objno-16]));
		Sperre |= ((objvalue&0x01)<<(objno-16));
	}
}
#endif


void restart_app(void)		// Alle Applikations-Parameter zurücksetzen
{
#ifdef in4
	P0M1=0x0F;	//P0_0-0_3 auf input only (high impedance!)
	P0M2=0x00;	// 0_4-0_7 auf  push-pull
	P0=0xFF;

#else
#ifndef IN8_2TE
	P0M1=0xFF;	//P0 auf input only (high impedance!)
	P0M2=0x00;
	P0=0xFF;
#else
	P0M1=0x00;	// P0_1 Biderektional, Rest PushPull
	P0M2=0xFD;
	P0=0x22;	// WRITE=1 SER_IN=1
#endif
#endif
	RTCCON=0x81;		// RTC starten

	timer=0;			// Timer-Variable, wird alle 65ms inkrementiert
/*
  EA=0;
  START_WRITECYCLE
  WRITE_BYTE(0x01,0x03,0x00)	// Herstellercode 0x0004 = Jung
  WRITE_BYTE(0x01,0x04,0x04)
//  WRITE_BYTE(0x01,0x05,0x70)	// Geräte Typ (2118) 7054h
//  WRITE_BYTE(0x01,0x06,0x54)  // 	"	"	"
//  WRITE_BYTE(0x01,0x07,0x02)	// Versionsnummer
  WRITE_BYTE(0x01,0x0C,0x00)	// PORT A Direction Bit Setting
  WRITE_BYTE(0x01,0x0D,0xFF)	// Run-Status (00=stop FF=run)
//  WRITE_BYTE(0x01,0x12,0x84)	// COMMSTAB Pointer
  STOP_WRITECYCLE

  EA=1;
*/

}
