#include "gameopt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
	gameopt_parse("Super Mario 64 (USA).z64\t720p\nbad line\nX.z64\t480p\r\nStar Fox 64 (USA) (Rev 1).z64\t720p\r\n");
	/* a game with no resolution of its own: GAMEOPT_DEFAULT (Settings > Picture > Resolution applies) */
	assert(gameopt_lines("Super Mario 64 (USA).z64")==720);
	assert(gameopt_lines("Star Fox 64 (USA) (Rev 1).z64")==720);
	assert(gameopt_lines("X.z64")==480 && gameopt_lines("nope")==GAMEOPT_DEFAULT && gameopt_lines(NULL)==GAMEOPT_DEFAULT);
	assert(gameopt_set_lines("New.z64",720)==0 && gameopt_lines("New.z64")==720);
	assert(gameopt_set_lines("Super Mario 64 (USA).z64",GAMEOPT_DEFAULT)==0 && gameopt_lines("Super Mario 64 (USA).z64")==GAMEOPT_DEFAULT);
	assert(gameopt_set_lines("X.z64",GAMEOPT_DEFAULT)==0);
	assert(gameopt_set_lines("a\tb.z64",720)==-1);
	char t[512]; int n=gameopt_text(t,sizeof t); assert(n==(int)strlen(t));
	assert(!strcmp(t,"Star Fox 64 (USA) (Rev 1).z64\t720p\nNew.z64\t720p\n"));
	assert(gameopt_text(NULL,0)==n);
	gameopt_parse(t); assert(gameopt_lines("New.z64")==720);
	/* a game's own picture settings: nothing set until the player sets it, and cleared again */
	assert(gameopt_picture("New.z64",GAMEOPT_SHAPE)==-1 && gameopt_picture("nope",GAMEOPT_MODE)==-1);
	assert(gameopt_set_picture("Only.z64",GAMEOPT_SHAPE,1)==0 && gameopt_picture("Only.z64",GAMEOPT_SHAPE)==1);
	assert(gameopt_lines("Only.z64")==GAMEOPT_DEFAULT);
	assert(gameopt_set_picture("New.z64",GAMEOPT_MODE,2)==0 && gameopt_set_picture("New.z64",GAMEOPT_SPEED,0)==0);
	n=gameopt_text(t,sizeof t);
	assert(!strcmp(t,"Star Fox 64 (USA) (Rev 1).z64\t720p\nNew.z64\t720p\tmode=2\tspeed=0\nOnly.z64\tshape=1\n"));
	gameopt_parse(t);
	assert(gameopt_picture("New.z64",GAMEOPT_MODE)==2 && gameopt_picture("New.z64",GAMEOPT_SPEED)==0 && gameopt_picture("New.z64",GAMEOPT_SHAPE)==-1);
	assert(gameopt_set_picture("Only.z64",GAMEOPT_SHAPE,-1)==0);
	n=gameopt_text(t,sizeof t); assert(!strstr(t,"Only.z64")); /* all default again: no line */
	gameopt_renamed("New.z64","Renamed.z64");
	assert(gameopt_lines("Renamed.z64")==720 && gameopt_lines("New.z64")==GAMEOPT_DEFAULT);
	gameopt_parse("Bad.z64\tmode=9\tspeed=x\n"); assert(gameopt_picture("Bad.z64",GAMEOPT_MODE)==-1);
	/* Fixes: a game code, kept beside the rest, cleared with NULL, and following a rename */
	gameopt_parse("Hack.z64\tfixes=NZLE\nBoth.z64\t720p\tfixes=NALE\nBad.z64\tfixes=nzle\nLong.z64\tfixes=NZLEX\n");
	assert(!strcmp(gameopt_fixes("Hack.z64"),"NZLE") && gameopt_lines("Hack.z64")==GAMEOPT_DEFAULT);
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
	/* native (2026-11-13): written, read back, and Default again clears it */
	gameopt_parse("Lambo.z64\tnative\n");
	assert(gameopt_lines("Lambo.z64")==GAMEOPT_NATIVE);
	assert(gameopt_set_lines("F1.z64",GAMEOPT_NATIVE)==0 && gameopt_lines("F1.z64")==GAMEOPT_NATIVE);
	n=gameopt_text(t,sizeof t); assert(!strcmp(t,"Lambo.z64\tnative\nF1.z64\tnative\n"));
	assert(gameopt_set_lines("F1.z64",GAMEOPT_DEFAULT)==0 && gameopt_lines("F1.z64")==GAMEOPT_DEFAULT);
	n=gameopt_text(t,sizeof t); assert(!strcmp(t,"Lambo.z64\tnative\n"));
	assert(gameopt_set_lines("Lambo.z64",999)==0 && gameopt_lines("Lambo.z64")==GAMEOPT_DEFAULT); /* anything else clears it */
	/* 480p of its own (2026-11-22): written as "480p" now that 480p is no longer the only default */
	assert(gameopt_set_lines("Own480.z64",480)==0 && gameopt_lines("Own480.z64")==480);
	n=gameopt_text(t,sizeof t); assert(!strcmp(t,"Own480.z64\t480p\n"));
	gameopt_parse(t); assert(gameopt_lines("Own480.z64")==480);
	/* precedence: the game's own wins, else Settings > Picture > Resolution */
	gameopt_parse("Mine720.z64\t720p\nMine480.z64\t480p\nMineNative.z64\tnative\nPicOnly.z64\tshape=1\n");
	assert(gameopt_draw_lines("Mine720.z64",480)==720 && gameopt_draw_lines("Mine720.z64",GAMEOPT_NATIVE)==720);
	assert(gameopt_draw_lines("Mine480.z64",720)==480 && gameopt_draw_lines("MineNative.z64",720)==GAMEOPT_NATIVE);
	assert(gameopt_draw_lines("PicOnly.z64",720)==720 && gameopt_draw_lines("Unknown.z64",720)==720);
	assert(gameopt_draw_lines("Unknown.z64",GAMEOPT_NATIVE)==GAMEOPT_NATIVE && gameopt_draw_lines(NULL,720)==720);
	assert(gameopt_draw_lines("Unknown.z64",480)==480 && gameopt_draw_lines("Unknown.z64",0)==480 && gameopt_draw_lines("Unknown.z64",999)==480);
	/* back to the default: the line keeps only what else is set, and follows the default again */
	assert(gameopt_set_lines("Mine720.z64",GAMEOPT_DEFAULT)==0 && gameopt_draw_lines("Mine720.z64",GAMEOPT_NATIVE)==GAMEOPT_NATIVE);
	n=gameopt_text(t,sizeof t);
	assert(!strcmp(t,"Mine480.z64\t480p\nMineNative.z64\tnative\nPicOnly.z64\tshape=1\n"));
	/* a game-options.txt from 1.3.0: 720p and native kept, a game without either follows the default */
	gameopt_parse("Mario.z64\t720p\tmode=1\nLambo.z64\tnative\nHack.z64\tfixes=NZLE\n");
	assert(gameopt_draw_lines("Mario.z64",GAMEOPT_NATIVE)==720 && gameopt_draw_lines("Lambo.z64",720)==GAMEOPT_NATIVE);
	assert(gameopt_draw_lines("Hack.z64",720)==720 && gameopt_draw_lines("Hack.z64",480)==480);
	n=gameopt_text(t,sizeof t); assert(!strcmp(t,"Mario.z64\t720p\tmode=1\nLambo.z64\tnative\nHack.z64\tfixes=NZLE\n"));
	/* a zip that replaced the ROM (or a rename): 1 when the line moved */
	gameopt_parse("Conker.z64\t720p\n"); assert(gameopt_renamed("Conker.z64","Conker.zip")==1 && gameopt_lines("Conker.zip")==720);
	assert(gameopt_renamed("Nope.z64","Nope.zip")==0);
	/* the name in any case; a line of the zip's own stays; a Rename changing only the case moves it */
	gameopt_parse("Conker.Z64\t720p\n"); assert(gameopt_renamed("Conker.z64","Conker.zip")==1 && gameopt_lines("Conker.zip")==720);
	gameopt_parse("Conker.z64\t720p\nconker.ZIP\tnative\n"); assert(gameopt_renamed("Conker.z64","Conker.zip")==0 && gameopt_lines("Conker.z64")==720);
	gameopt_parse("conker.z64\t720p\n"); assert(gameopt_renamed("conker.z64","Conker.z64")==1 && gameopt_lines("Conker.z64")==720);
	/* the widescreen cheat's Shape (2026-12-17): shape=2, and the Shape kept from before it (shapekept=-1 Default, 0, 1) */
	gameopt_parse("Wide.z64\tshape=2\tshapekept=1\nKeptDef.z64\tshapekept=-1\nOld.z64\tshape=3\n");
	assert(GAMEOPT_SHAPE_CHEAT==2 && gameopt_picture("Wide.z64",GAMEOPT_SHAPE)==GAMEOPT_SHAPE_CHEAT && gameopt_shape_kept("Wide.z64")==1);
	assert(gameopt_shape_kept("KeptDef.z64")==-1 && gameopt_picture("KeptDef.z64",GAMEOPT_SHAPE)==-1); /* a kept Shape alone keeps the line */
	assert(gameopt_picture("Old.z64",GAMEOPT_SHAPE)==-1 && gameopt_shape_kept("Old.z64")==-2);
	assert(gameopt_shape_kept("nope")==-2 && gameopt_shape_kept(NULL)==-2);
	n=gameopt_text(t,sizeof t);
	assert(!strcmp(t,"Wide.z64\tshape=2\tshapekept=1\nKeptDef.z64\tshapekept=-1\n"));
	assert(gameopt_set_picture("Mk.z64",GAMEOPT_SHAPE,GAMEOPT_SHAPE_CHEAT)==0 && gameopt_set_shape_kept("Mk.z64",0)==0);
	assert(gameopt_picture("Mk.z64",GAMEOPT_SHAPE)==2 && gameopt_shape_kept("Mk.z64")==0);
	assert(gameopt_set_picture("Mk.z64",GAMEOPT_SHAPE,3)==0 && gameopt_picture("Mk.z64",GAMEOPT_SHAPE)==-1); /* past the cheat: cleared */
	assert(gameopt_set_picture("Mk.z64",GAMEOPT_SHAPE,2)==0);
	n=gameopt_text(t,sizeof t); assert(strstr(t,"Mk.z64\tshape=2\tshapekept=0\n"));
	/* -2 clears it (anything else outside -1..1 too); a line with nothing left goes */
	assert(gameopt_set_shape_kept("KeptDef.z64",-2)==0 && gameopt_shape_kept("KeptDef.z64")==-2);
	assert(gameopt_set_shape_kept("Mk.z64",2)==0 && gameopt_shape_kept("Mk.z64")==-2);
	assert(gameopt_set_shape_kept("Never.z64",-2)==0);
	n=gameopt_text(t,sizeof t); assert(!strcmp(t,"Wide.z64\tshape=2\tshapekept=1\nMk.z64\tshape=2\n"));
	assert(gameopt_set_shape_kept("a\tb.z64",1)==-1);
	gameopt_parse("Bad1.z64\tshapekept=2\nBad2.z64\tshapekept=x\nBad3.z64\tshapekept=-2\nBad4.z64\tshapekept=-12\nBad5.z64\tshapekept=\n");
	assert(gameopt_text(NULL,0)==0 && gameopt_shape_kept("Bad1.z64")==-2 && gameopt_shape_kept("Bad4.z64")==-2);
	/* a rename carries it, with the Shape */
	gameopt_parse("Wide.z64\tshape=2\tshapekept=-1\n");
	assert(gameopt_renamed("Wide.z64","Wide.zip")==1 && gameopt_shape_kept("Wide.zip")==-1 && gameopt_picture("Wide.zip",GAMEOPT_SHAPE)==2);
	assert(gameopt_shape_kept("Wide.z64")==-2);
	/* the widescreen cheat turned on or off (2026-12-17): the new Shape and the Shape kept */
	{ int k;
	k=-2; assert(gameopt_shape_next(-1,&k,GAMEOPT_SHAPE_CHEAT)==2 && k==-1); /* on: Default kept */
	k=-2; assert(gameopt_shape_next(0,&k,GAMEOPT_SHAPE_CHEAT)==2 && k==0);
	k=1; assert(gameopt_shape_next(1,&k,GAMEOPT_SHAPE_CHEAT)==2 && k==1); /* a stale kept: the Shape now wins */
	k=-2; assert(gameopt_shape_next(1,&k,GAMEOPT_SHAPE_CHEAT)==2 && k==1);
	k=0; assert(gameopt_shape_next(2,&k,GAMEOPT_SHAPE_CHEAT)==2 && k==0); /* on already: kept stays */
	k=-2; assert(gameopt_shape_next(2,&k,GAMEOPT_SHAPE_CHEAT)==2 && k==-2);
	k=-2; assert(gameopt_shape_next(7,&k,GAMEOPT_SHAPE_CHEAT)==2 && k==-1); /* not a Shape: Default kept */
	k=0; assert(gameopt_shape_next(2,&k,GAMEOPT_SHAPE_KEPT)==0 && k==-2); /* Off in Cheats: the kept one back */
	k=1; assert(gameopt_shape_next(2,&k,GAMEOPT_SHAPE_KEPT)==1 && k==-2);
	k=-1; assert(gameopt_shape_next(2,&k,GAMEOPT_SHAPE_KEPT)==-1 && k==-2);
	k=-2; assert(gameopt_shape_next(2,&k,GAMEOPT_SHAPE_KEPT)==-1 && k==-2); /* none kept: Default */
	k=0; assert(gameopt_shape_next(1,&k,GAMEOPT_SHAPE_KEPT)==1 && k==-2); /* not on: the Shape stays */
	k=0; assert(gameopt_shape_next(2,&k,-1)==-1 && k==-2); /* another Shape picked (Picture): it, kept cleared */
	k=-1; assert(gameopt_shape_next(2,&k,1)==1 && k==-2);
	k=1; assert(gameopt_shape_next(-1,&k,0)==0 && k==-2);
	k=-2; assert(gameopt_shape_next(0,&k,1)==1 && k==-2); }
	/* the game's Shape as drawn: shape=2 is 16:9 with its widescreen cheat, Default without one */
	gameopt_parse("Wide.z64\tshape=2\nFlat.z64\tshape=0\nStr.z64\tshape=1\n");
	assert(gameopt_shape_drawn("Wide.z64",1)==1 && gameopt_shape_drawn("Wide.z64",0)==-1);
	assert(gameopt_shape_drawn("Flat.z64",1)==0 && gameopt_shape_drawn("Flat.z64",0)==0 && gameopt_shape_drawn("Str.z64",0)==1);
	assert(gameopt_shape_drawn("nope",1)==-1 && gameopt_shape_drawn(NULL,1)==-1);
	(void)n;
	puts("gameopt ok"); return 0; }
