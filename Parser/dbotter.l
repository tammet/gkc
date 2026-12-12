/*
*
* Copyright (c) Tanel Tammet 2004-2019
*
* Contact: tanel.tammet@gmail.com                 
*
* This file is part of GKC
*
* GKC is free software: you can redistribute it and/or modify
* it under the terms of the GNU Affero General Public License as published by
* the Free Software Foundation, either version 3 of the License, or
* (at your option) any later version.
* 
* GKC is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
* 
* You should have received a copy of the GNU Affero General Public License
* along with GKC.  If not, see <http://www.gnu.org/licenses/>.
*
*/

 /** @file dbotter.l
 *  Lexer rules for otter parser
 *
 */


%{
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dbotterparse.h"
#include "dbotter.tab.h"

/*  reentrant stuff starts */

#define PARM    yyget_extra(yyscanner)
/* the scanner proper is wg_yyotterlex_raw; wg_yyotterlex (at the end of this file)
   calls it and records in PARM->lexendterm whether the token can end a term */
#define YY_DECL int wg_yyotterlex_raw(YYSTYPE * yylval_param, yyscan_t yyscanner)

/*
#define YY_INPUT(buffer, res, max_size)             \
  if (PARM->foo!=NULL) { \
    do {                                                \
        if (PARM->pos >= PARM->length)                  \
            res = YY_NULL;                              \
        else                                            \
        {                                               \
            res = PARM->length - PARM->pos;             \
            res > (int)max_size ? res = max_size : 0;   \
            memcpy(buffer, PARM->buf + PARM->pos, res); \
            PARM->pos += res;                           \
        }                                               \
    } while (0);\
  } else { \
    int c = getchar(); \
    res = ((c == EOF) ? YY_NULL : (buffer[0] = c, 1)); \
  } 
*/


#define YY_INPUT(buffer, res, max_size)             \
  if (PARM->foo!=NULL) { \
    do {                                                \
        if (PARM->pos >= PARM->length)                  \
            res = YY_NULL;                              \
        else                                            \
        {                                               \
            res = PARM->length - PARM->pos;             \
            res > (int)max_size ? res = max_size : 0;   \
            memcpy(buffer, PARM->buf + PARM->pos, res); \
            PARM->pos += res;                           \
        }                                               \
    } while (0);\
  } else { \
    int n = fread(buffer,1,max_size,stdin); \
    if (n<=0) res=YY_NULL;\
    else res=n; \
  } 


/*

void
lex_parsestr(const char *s)
{
        YY_BUFFER_STATE yyhandle;

        yyhandle = YY_CURRENT_BUFFER;
        yy_scan_string(s);
        yylex();
        yy_delete_buffer(YY_CURRENT_BUFFER);
        yy_switch_to_buffer(yyhandle);
}

*/

/* static: dbprolog.l used to declare identical copies, which linked only via
   pre-gcc-10 common-symbol merging; keep these lexer-local */
static char linebuf[1024];
/* buffer of a quoted token: starts as a static array and grows for long
   strings; an old block is not freed, since the parser may still hold a
   pointer to the previous token */
static char elmparsestrbuf_init[1024];
static char *elmparsestrbuf=elmparsestrbuf_init;
static size_t elmparsestrbuf_size=sizeof(elmparsestrbuf_init);
static char *s;

/* append c to the quoted token, keeping one byte for the closing 0 */
static void wg_strbuf_put(char c) {
  size_t pos=s-elmparsestrbuf;
  char *nbuf;
  if (pos+1>=elmparsestrbuf_size) {
    nbuf=(char*)malloc(2*elmparsestrbuf_size);
    if (nbuf==NULL) return; /* out of memory: the string is cut */
    memcpy(nbuf,elmparsestrbuf,pos);
    elmparsestrbuf=nbuf;
    elmparsestrbuf_size=2*elmparsestrbuf_size;
    s=nbuf+pos;
  }
  *s++=c;
}

%}

%option reentrant 
%option bison-bridge
%option noyywrap
%option yylineno 
%option nounput
%option noinput


%x STRSTATE 
%x QUOTESTATE
%x COMMENT



DIGIT    [0-9]
/* utf-8: a byte >= 0x80 is part of a utf-8 character and is a word
   constituent; a word may also start with one, and is then an ATOM (the
   caps-as-var test in dbparse.c only accepts ASCII uppercase).
   See /opt/gk/Doc/MEMO_input_robustness.md I1/M2 and the same policy in
   gk Converter/convcommon.c. 
   The signs + - * / are operators and no part of a name: a-5 is a - 5
   (2026-12-12; before, a-5 and X-1 were one name). */
ID       [a-zA-Z\x80-\xff][a-zA-Z0-9_:<>\x80-\xff]*

%%

"!-"|"<"|">"|">="  {
              parseprintf( "an op: %s", yytext);
              *yylval=yytext;	      
              return URI; 
	    }

"!="  {
              parseprintf( "an neq: %s", yytext);
              *yylval=yytext;	      
              return NEQ; 
	    }
      

"="   {
              parseprintf( "an eq: %s", yytext);
              *yylval=yytext;	      
              return EQ; 
	    }      

"=>"   {
              parseprintf( "an rimp: %s", yytext);
              *yylval=yytext;	      
              return IMP; 
	    } 

"<="   {
              parseprintf( "an limp: %s", yytext);
              *yylval=yytext;	      
              return RIMP; 
	    }       

"<=>"   {
              parseprintf( "an eqv: %s", yytext);
              *yylval=yytext;	      
              return EQV; 
	    }      

"<~>"   {
              parseprintf( "an eqv: %s", yytext);
              *yylval=yytext;	      
              return NEQV; 
	    } 

"~&"   {
              parseprintf( "an eqv: %s", yytext);
              *yylval=yytext;	      
              return NAND; 
	    }

"~|"   {
              parseprintf( "an eqv: %s", yytext);
              *yylval=yytext;	      
              return NOR; 
	    }

"@"   {
              parseprintf( "an @: %s", yytext);
              *yylval=yytext;	      
              return AT; 
	    }      

"''"   {
              parseprintf( "an emptystring: %s", yytext);
              *yylval="$emptystr";	      
              return EMPTYSTRING; 
	    }  

  /* a sign directly before a number is part of the number (TPTP signed numbers),
     unless the token before it can end a term: then the sign is an operator, as in 3-5 */
[-+]{DIGIT}+    {
              if (PARM->lexendterm) { yyless(1); return yytext[0]; }
              *yylval=yytext;
              return TINT;
	    }
[-+]{DIGIT}+"."{DIGIT}+    {
              if (PARM->lexendterm) { yyless(1); return yytext[0]; }
              *yylval=yytext;
              return TFLOAT;
	    }

{DIGIT}+    { parseprintf( "An integer: %s (%d)\n",yytext,atoi(yytext));	           
              *yylval=yytext;              
              return TINT; 
	    }
{DIGIT}+"."{DIGIT}+    {
              parseprintf( "A float: %s", yytext);
              *yylval=yytext;	      
              return TFLOAT; 
	    }
	    
{DIGIT}{DIGIT}{DIGIT}{DIGIT}"-"{DIGIT}{DIGIT}"-"{DIGIT}{DIGIT} {
              parseprintf( "A date: %s\n", yytext);
              *yylval=yytext;	      
              return TDATE;      
      }
      
{DIGIT}{DIGIT}":"{DIGIT}{DIGIT}":"{DIGIT}{DIGIT} {
              parseprintf( "A time: %s\n", yytext);			  
	            *yylval=yytext; 
              return TIME; 
	    }  	    

\"              { BEGIN STRSTATE; s = elmparsestrbuf; } 
<STRSTATE>\\n   { wg_strbuf_put('\n'); } 
<STRSTATE>\\t   { wg_strbuf_put('\t'); } 
<STRSTATE>\\\"  { wg_strbuf_put('\"'); } 
<STRSTATE>\\\\  { wg_strbuf_put('\\'); } 
<STRSTATE>\"    { *s = 0; BEGIN 0; 
                  parseprintf("found '%s'\n", elmparsestrbuf); 
		              *yylval=elmparsestrbuf;
		              return UNIQUEURI;
                } 
<STRSTATE>\n    { wg_strbuf_put('\n'); 
                 /* parseprintf("elm parser error: invalid string (newline in string)"); 
                    exit(1); 
		             */   
	        } 
<STRSTATE>.     { wg_strbuf_put(*yytext); }


\'              { BEGIN QUOTESTATE; s = elmparsestrbuf; } /* *s++ = '#';}  */
<QUOTESTATE>\\n   { wg_strbuf_put('\n'); } 
<QUOTESTATE>\\t   { wg_strbuf_put('\t'); } 
<QUOTESTATE>\\\'  { wg_strbuf_put('\''); } 
<QUOTESTATE>\\\\  { wg_strbuf_put('\\'); } 
<QUOTESTATE>\'    { *s = 0; BEGIN 0; 
                  parseprintf("found '%s'\n", elmparsestrbuf); 
		              *yylval=elmparsestrbuf;
		              return CONSTURI;
                } 
<QUOTESTATE>\n    { wg_strbuf_put('\n'); 
                 /* parseprintf("elm parser error: invalid string (newline in quote)"); 
                    exit(1); 
		             */   
	        } 
<QUOTESTATE>.     { wg_strbuf_put(*yytext); }


"/*"         BEGIN(COMMENT);  

<COMMENT>[^*\n]*        /* eat anything that's not a '*' */
<COMMENT>"*"+[^*/\n]*   /* eat up '*'s not followed by '/'s */
<COMMENT>\n             ;
<COMMENT>"*"+"/"        BEGIN(INITIAL);

{ID}  {
	      parseprintf( "An identifier: %s\n", yytext );
	      *yylval=yytext;
	      return URI;
	    }  
      
[$]{ID}  {
	      parseprintf( "An identifier: %s\n", yytext );
	      *yylval=yytext;
	      return URI;
	    }      

[?]{ID} {
	        parseprintf( "A variable: %s\n", yytext );
	        *yylval=yytext;
	        return VAR;
	      } 

\n.* { strncpy(linebuf, yytext+1, sizeof(linebuf)-1);
       yyless(1);      
     }

"%".*  { } /* eat up line comment until end of line */

[-] return '-';
[~] return '~';
[|] return '|';
[)] return ')';
[(] return '(';
[}] return '}';
[{] return '{';
[,] return ',';
[.] return '.';

[\]] return ']';
[\[] return '[';
[!] return '!';
[?] return '?';
[:] return ':';
[&] return '&';

[*] return '*';
[/] return '/';
[+] return '+';

<<EOF>>     { parseprintf("file end\n"); 
              //return FILEEND; 
	            yyterminate();
	          }

[ \t]+     /* eat up whitespace */

.         { parseprintf( "Unrecognized character: %s\n", yytext ); }


%%


void wg_yyottererror (parse_parm* parm, void* scanner, const char* msg) {
  int i;
  char *s;
  //char* errmsg;
  //printf("\n yyerror called with xx msg %s\n",msg);
  /*
  if (linebuf!=NULL) {
    for(i=0;linebuf[i]!=0;i++) {
      if (linebuf[i]=='"') linebuf[i]='\'';
    }
  }
  */
  for(i=0;linebuf[i]!=0;i++) {
    if (linebuf[i]=='"') linebuf[i]='\'';
  }
  s=yyget_text(scanner);
  if (s!=NULL) {
    for(i=0;s[i]!=0;i++) {
      if (s[i]=='"') s[i]='\'';
    }
  }
  if (parm->errmsg) return;
  parm->errmsg=malloc(2000);
  if (1) { //(parm->json) {
    snprintf(parm->errmsg,2000,"{\"error\": \"%s: file %s place '%s' in line %d:\n%s\"}", 
          msg,parm->filename,s,yyget_lineno(scanner),linebuf);
  } else {
    snprintf(parm->errmsg,2000,"error: %s: file %s place '%s' in line %d:\n%s", 
          msg,parm->filename,s,yyget_lineno(scanner),linebuf);
  }        
  (parm->errmsg)[2000-1]=0;
  // printf("{\"error\": \"%s: file %s place '%s' in line %d:\n%s\"}\n", 
  //        msg,parm->filename,s,yyget_lineno(scanner),linebuf);  
}

   

/* the scanner as the parser calls it: a sign is part of a number only when the
   token before it cannot end a term (see the rules of [-+]{DIGIT}+ above) */
int wg_yyotterlex(YYSTYPE *yylval_param, yyscan_t yyscanner) {
  int tok=wg_yyotterlex_raw(yylval_param,yyscanner);
  parse_parm* parm=yyget_extra(yyscanner);
  parm->lexendterm=(tok==TINT || tok==TFLOAT || tok==TDATE || tok==TIME ||
                    tok==URI || tok==CONSTURI || tok==UNIQUEURI || tok==VAR ||
                    tok==ID || tok==TCONST || tok==EMPTYSTRING ||
                    tok==')' || tok==']' || tok=='}');
  return tok;
}
