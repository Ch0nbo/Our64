#include "gameopt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
	gameopt_parse("Super Mario 64 (USA).z64\t720p\nbad line\nX.z64\t480p\r\nStar Fox 64 (USA) (Rev 1).z64\t720p\r\n");
	assert(gameopt_lines("Super Mario 64 (USA).z64")==720);
	assert(gameopt_lines("Star Fox 64 (USA) (Rev 1).z64")==720);
	assert(gameopt_lines("X.z64")==480 && gameopt_lines("nope")==480 && gameopt_lines(NULL)==480);
	assert(gameopt_set_lines("New.z64",720)==0 && gameopt_lines("New.z64")==720);
	assert(gameopt_set_lines("Super Mario 64 (USA).z64",480)==0 && gameopt_lines("Super Mario 64 (USA).z64")==480);
	assert(gameopt_set_lines("a\tb.z64",720)==-1);
	char t[512]; int n=gameopt_text(t,sizeof t); assert(n==(int)strlen(t));
	assert(!strcmp(t,"Star Fox 64 (USA) (Rev 1).z64\t720p\nNew.z64\t720p\n"));
	assert(gameopt_text(NULL,0)==n);
	gameopt_parse(t); assert(gameopt_lines("New.z64")==720);
	/* a game's own picture settings: nothing set until the player sets it, and cleared again */
	assert(gameopt_picture("New.z64",GAMEOPT_SHAPE)==-1 && gameopt_picture("nope",GAMEOPT_MODE)==-1);
	assert(gameopt_set_picture("Only.z64",GAMEOPT_SHAPE,1)==0 && gameopt_picture("Only.z64",GAMEOPT_SHAPE)==1);
	assert(gameopt_lines("Only.z64")==480);
	assert(gameopt_set_picture("New.z64",GAMEOPT_MODE,2)==0 && gameopt_set_picture("New.z64",GAMEOPT_SPEED,0)==0);
	n=gameopt_text(t,sizeof t);
	assert(!strcmp(t,"Star Fox 64 (USA) (Rev 1).z64\t720p\nNew.z64\t720p\tmode=2\tspeed=0\nOnly.z64\tshape=1\n"));
	gameopt_parse(t);
	assert(gameopt_picture("New.z64",GAMEOPT_MODE)==2 && gameopt_picture("New.z64",GAMEOPT_SPEED)==0 && gameopt_picture("New.z64",GAMEOPT_SHAPE)==-1);
	assert(gameopt_set_picture("Only.z64",GAMEOPT_SHAPE,-1)==0);
	n=gameopt_text(t,sizeof t); assert(!strstr(t,"Only.z64")); /* all default again: no line */
	gameopt_renamed("New.z64","Renamed.z64");
	assert(gameopt_lines("Renamed.z64")==720 && gameopt_lines("New.z64")==480);
	gameopt_parse("Bad.z64\tmode=9\tspeed=x\n"); assert(gameopt_picture("Bad.z64",GAMEOPT_MODE)==-1);
	/* Fixes: a game code, kept beside the rest, cleared with NULL, and following a rename */
	gameopt_parse("Hack.z64\tfixes=NZLE\nBoth.z64\t720p\tfixes=NALE\nBad.z64\tfixes=nzle\nLong.z64\tfixes=NZLEX\n");
	assert(!strcmp(gameopt_fixes("Hack.z64"),"NZLE") && gameopt_lines("Hack.z64")==480);
	assert(!strcmp(gameopt_fixes("Both.z64"),"NALE") && gameopt_lines("Both.z64")==720);
	assert(!gameopt_fixes("Bad.z64") && !gameopt_fixes("Long.z64") && !gameopt_fixes("nope") && !gameopt_fixes(NULL));
	assert(gameopt_set_fixes("New.z64","NKTE")==0 && !strcmp(gameopt_fixes("New.z64"),"NKTE"));
	assert(gameopt_set_fixes("New.z64","bad!")==-1 && !strcmp(gameopt_fixes("New.z64"),"NKTE"));
	n=gameopt_text(t,sizeof t);
	assert(!strcmp(t,"Hack.z64\tfixes=NZLE\nBoth.z64\t720p\tfixes=NALE\nNew.z64\tfixes=NKTE\n"));
	assert(gameopt_set_fixes("Hack.z64",NULL)==0 && !gameopt_fixes("Hack.z64"));
	assert(gameopt_set_fixes("Never.z64",NULL)==0 && !gameopt_fixes("Never.z64"));
	n=gameopt_text(t,sizeof t); assert(!strstr(t,"Hack.z64") && !strstr(t,"Never.z64"));
	gameopt_renamed("New.z64","Moved.z64");
	assert(!strcmp(gameopt_fixes("Moved.z64"),"NKTE") && !gameopt_fixes("New.z64"));
	/* None (2026-11-22): fixes=none, written and read back; "NONE" stays a game code */
	assert(gameopt_set_fixes("Own.z64","none")==0 && !strcmp(gameopt_fixes("Own.z64"),"none"));
	n=gameopt_text(t,sizeof t); assert(strstr(t,"Own.z64\tfixes=none\n"));
	gameopt_parse("Own2.z64\tfixes=none\nCaps.z64\tfixes=NONE\nNo.z64\tfixes=nonE\n");
	assert(!strcmp(gameopt_fixes("Own2.z64"),"none") && !strcmp(gameopt_fixes("Caps.z64"),"NONE") && !gameopt_fixes("No.z64"));
	/* native (2026-11-13): written, read back, and 480p again clears it */
	gameopt_parse("Lambo.z64\tnative\n");
	assert(gameopt_lines("Lambo.z64")==GAMEOPT_NATIVE);
	assert(gameopt_set_lines("F1.z64",GAMEOPT_NATIVE)==0 && gameopt_lines("F1.z64")==GAMEOPT_NATIVE);
	n=gameopt_text(t,sizeof t); assert(!strcmp(t,"Lambo.z64\tnative\nF1.z64\tnative\n"));
	assert(gameopt_set_lines("F1.z64",480)==0 && gameopt_lines("F1.z64")==480);
	n=gameopt_text(t,sizeof t); assert(!strcmp(t,"Lambo.z64\tnative\n"));
	assert(gameopt_set_lines("Lambo.z64",999)==0 && gameopt_lines("Lambo.z64")==480); /* anything else is 480p */
	(void)n;
	puts("gameopt ok"); return 0; }
