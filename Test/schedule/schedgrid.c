/* schedgrid: compares the runs of the automatic schedule written from the
   tables (make_auto_runs, Reasoner/makeguide.c) with the runs of the code of
   before the tables (Test/schedule/makeguide_old.c) on a grid of input facts:
   every clause-count threshold and the count next to it, every combination of
   the flags and keys that make_auto_guide (Reasoner/analyze.c) can give
   together, the LTB iterations. Prints the count of points and of differences
   and the first differences; exit code 1 when a point differs.
   Modes (the first argument):
   exact     the texts are equal, byte by byte;
   norepeat  the new text is the old one without the runs that repeat an
             earlier run of their block (the same limit and the same keys and
             values; the key order and the order of the strategy items
             ignored), in the same order;
   sameset   in every block the new runs are those of norepeat, in any order;
             the blank lines, the prop block and the count of runs before the
             special block are those of norepeat;
   subset    every new run is a run of the old text (the same line), each
             at most as often as there, and the prop block is that of the old
             text (the browser lists, and the lists with compactstrats).
   compact   no old text: the new text with the key compactstrats is the new
             text without it minus whole run lines, in the same order; the
             other lines are equal, and so is the count of kept runs before
             the special block. Also counts the points where the key leaves
             no run.
   A second argument compact sets the key compactstrats to 1, nocompact to 0
   (the default of the build otherwise).
   Build and run: Test/schedule/run.sh (also with -D__EMSCRIPTEN__). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "makeguide.h"

typedef guide_facts old_guide_facts;
int old_make_auto_runs(char* buf, int pos, int bufsize, const old_guide_facts* f,
                       int (*ground)(void* ctx, char* buf, int pos, int eq, int ueq), void* ctx, int* special_pos);

#define BUFSIZE 1000000
static char bufold[BUFSIZE], bufnew[BUFSIZE], bufkept[BUFSIZE];

/* the normal form of a run line: no blanks outside strings, the items of the
   strategy list sorted, the pairs sorted */
static int cmpstr(const void* a, const void* b) { return strcmp(*(char* const*)a, *(char* const*)b); }
static void normal(const char* t, int n, char* out) {
  char s[2048], *pairs[64], *items[32], res[64][1100]; int k=0, i, np=0, depth=0, instr=0, start;
  for(i=0;i<n && k<2000;i++) { char c=t[i]; if (c=='"') instr=!instr; if (!instr && (c==' ' || c=='\n')) continue; s[k++]=c; }
  s[k]=0;
  if (k && s[k-1]==',') s[--k]=0;
  if (k<2 || s[0]!='{' || s[k-1]!='}') { fprintf(stderr,"not a run: %s\n",s); exit(2); }
  s[k-1]=0; start=1; instr=0;
  for(i=1;;i++) {
    char c=s[i];
    if (c=='"') instr=!instr;
    if (!instr && c=='[') depth++;
    if (!instr && c==']') depth--;
    if (c==0 || (!instr && depth==0 && c==',')) { s[i]=0; if (np<64) pairs[np++]=s+start; start=i+1; if (c==0) break; }
  }
  for(i=0;i<np;i++) {
    char* b=strchr(pairs[i],'[');
    if (b) {
      char tmp[1024], *e=strrchr(pairs[i],']'), *q; int ni=0, j, m;
      *e=0; snprintf(tmp,sizeof(tmp),"%s",b+1);
      for(q=strtok(tmp,",");q && ni<32;q=strtok(NULL,",")) items[ni++]=q;
      qsort(items,ni,sizeof(char*),cmpstr);
      m=snprintf(res[i],1100,"%.*s[",(int)(b-pairs[i]),pairs[i]);
      for(j=0;j<ni;j++) m+=snprintf(res[i]+m,1100-m,"%s%s",(j?",":""),items[j]);
      snprintf(res[i]+m,1100-m,"]"); pairs[i]=res[i];
    }
  }
  qsort(pairs,np,sizeof(char*),cmpstr);
  k=0; for(i=0;i<np;i++) k+=sprintf(out+k,"%s;",pairs[i]);
}

/* the lines of a text */
#define MAXLINES 4000
typedef struct { const char* s; int n; } line;
static int lines_of(const char* b, int n, line* ls) {
  int k=0, i=0;
  while (i<n) { int j=i; while (j<n && b[j]!='\n') j++; ls[k].s=b+i; ls[k].n=j-i+1; k++; i=j+1; }
  return k;
}
static int isrun(const line* l) { return l->n>1 && l->s[0]=='{' && strncmp(l->s,"{\"prop_block\"",13); }

/* the old text without the runs that repeat an earlier run of their block, in
   bufkept; the count of runs before old position sold in *kept_before */
static char normals[MAXLINES][2048];
static int remove_repeats(const char* b, int n, int sold, int* kept_before) {
  static line ls[MAXLINES]; int nl=lines_of(b,n,ls), i, j, blockstart=0, m=0, off=0;
  *kept_before=0;
  for(i=0;i<nl;i++) {
    int keep=1;
    if (ls[i].n==1) blockstart=i+1;
    else if (isrun(&ls[i])) {
      normal(ls[i].s,ls[i].n,normals[i]);
      for(j=blockstart;j<i;j++) if (isrun(&ls[j]) && !strcmp(normals[j],normals[i])) { keep=0; break; }
    }
    if (keep) { memcpy(bufkept+m,ls[i].s,ls[i].n); m+=ls[i].n; if (off<sold && isrun(&ls[i])) (*kept_before)++; }
    off+=ls[i].n;
  }
  return m;
}
/* subset: every run of b is a run of a, at most as often; the prop lines equal */
static int cmprunline(const line* x, const line* y) {
  int nx=x->n, ny=y->n;
  if (nx>1 && x->s[nx-2]==',') nx--; if (ny>1 && y->s[ny-2]==',') ny--;
  if (nx!=ny) return nx-ny;
  return memcmp(x->s,y->s,nx-1);
}
static int cmprunline_q(const void* a, const void* b) { return cmprunline(a,b); }
static int is_subset(const char* a, int na, const char* b, int nb) {
  static line la[MAXLINES], lb[MAXLINES], ra[MAXLINES], rb[MAXLINES], pa[MAXLINES], pb[MAXLINES];
  int ka=lines_of(a,na,la), kb=lines_of(b,nb,lb), n1=0, n2=0, p1=0, p2=0, i, j;
  for(i=0;i<ka;i++) { if (isrun(&la[i])) ra[n1++]=la[i]; else if (la[i].n>1) pa[p1++]=la[i]; }
  for(i=0;i<kb;i++) { if (isrun(&lb[i])) rb[n2++]=lb[i]; else if (lb[i].n>1) pb[p2++]=lb[i]; }
  if (p1!=p2) return 0;
  for(i=0;i<p1;i++) if (pa[i].n!=pb[i].n || memcmp(pa[i].s,pb[i].s,pa[i].n)) return 0;
  qsort(ra,n1,sizeof(line),cmprunline_q); qsort(rb,n2,sizeof(line),cmprunline_q);
  for(i=0,j=0;i<n2;i++,j++) {
    while (j<n1 && cmprunline(&ra[j],&rb[i])<0) j++;
    if (j>=n1 || cmprunline(&ra[j],&rb[i])) return 0;
  }
  return 1;
}
static int runs_before(const char* b, int pos);
/* compact: b is a with some run lines removed, in order; the other lines
   equal; sa, sb the special positions of a and b (-1: none) */
static int is_deletion(const char* a, int na, int sa, const char* b, int nb, int sb) {
  static line la[MAXLINES], lb[MAXLINES];
  int ka=lines_of(a,na,la), kb=lines_of(b,nb,lb), i=0, j=0, kept_before=0;
  for(;i<ka;i++) {
    int same=(j<kb && (isrun(&la[i]) ? (isrun(&lb[j]) && !cmprunline(&la[i],&lb[j]))
                                     : (la[i].n==lb[j].n && !memcmp(la[i].s,lb[j].s,la[i].n))));
    if (same) { if (isrun(&la[i]) && sa>=0 && la[i].s-a<sa) kept_before++; j++; }
    else if (!isrun(&la[i])) return 0;
  }
  if (j<kb) return 0;
  if ((sa<0) != (sb<0)) return 0;
  return sa<0 || kept_before==runs_before(b,sb);
}
static int runs_of(const char* b, int n) {
  static line l[MAXLINES]; int k=lines_of(b,n,l), i, c=0;
  for(i=0;i<k;i++) if (isrun(&l[i])) c++;
  return c;
}
static int runs_before(const char* b, int pos) {
  static line ls[MAXLINES]; int nl=lines_of(b,pos,ls), i, c=0;
  for(i=0;i<nl;i++) if (isrun(&ls[i])) c++;
  return c;
}
static int cmpline(const void* a, const void* b) {
  const line* x=a; const line* y=b; int n=(x->n<y->n ? x->n : y->n), c=memcmp(x->s,y->s,n);
  return c ? c : x->n-y->n;
}
/* sameset: the blocks of a and b have the same runs; the other lines are equal in order */
static int same_sets(const char* a, int na, const char* b, int nb) {
  static line la[MAXLINES], lb[MAXLINES], ra[MAXLINES], rb[MAXLINES];
  int ka=lines_of(a,na,la), kb=lines_of(b,nb,lb), i=0, j=0;
  while (i<ka || j<kb) {
    int n1=0, n2=0, x;
    while (i<ka && isrun(&la[i])) ra[n1++]=la[i++];
    while (j<kb && isrun(&lb[j])) rb[n2++]=lb[j++];
    if (n1!=n2) return 0;
    qsort(ra,n1,sizeof(line),cmpline); qsort(rb,n2,sizeof(line),cmpline);
    for(x=0;x<n1;x++) if (cmpline(&ra[x],&rb[x])) return 0;
    if (i<ka && j<kb) { if (la[i].n!=lb[j].n || memcmp(la[i].s,lb[j].s,la[i].n)) return 0; i++; j++; }
    else if (i<ka || j<kb) return 0;
  }
  return 1;
}

/* the prop block is written in Reasoner/analyze.c from the clauses: here a mark */
static int ground_mark(void* ctx, char* b, int pos, int eq, int ueq) {
  (void)ctx;
  return pos+sprintf(b+pos,"{\"prop_block\":%d},\n",eq*2+ueq);
}

static const int sizes[]={1,5,6,9,10,15,16,49,50,51,99,100,499,500,999,1000,9999,10000,500000,500001,99999999,100000000};
#define NSIZES ((int)(sizeof(sizes)/sizeof(sizes[0])))
/* the LTB mode (guideparam 1): the first and the last iteration */
static const long ltbloops[][2]={{0,1000},{0,0},{1,1},{0,2},{2,4}};

int main(int argc, char** argv) {
  long points=0, diffs=0;
  int cls, si, kb, ltb, q, qp, sk, eqpre, ef, lpo, bd, sa, lr, gj, ew, urr, gb, mode, verbose;
  guide_facts f;
  long noruns=0;
  if (argc<2 || (strcmp(argv[1],"exact") && strcmp(argv[1],"norepeat") && strcmp(argv[1],"sameset") && strcmp(argv[1],"subset") && strcmp(argv[1],"compact"))) {
    fprintf(stderr,"use: schedgrid exact|norepeat|sameset|subset|compact [compact|nocompact] [verbose]\n"); return 2;
  }
  mode=(!strcmp(argv[1],"exact") ? 0 : (!strcmp(argv[1],"norepeat") ? 1 : (!strcmp(argv[1],"sameset") ? 2 : (!strcmp(argv[1],"subset") ? 3 : 4))));
  if (argc>2 && !strcmp(argv[2],"compact")) wr_compactstrats=1;
  if (argc>2 && !strcmp(argv[2],"nocompact")) wr_compactstrats=0;
  verbose=(argc>3);
  for(cls=0;cls<3;cls++) // 0 UEQ, 1 equality, 2 no equality
  for(si=0;si<NSIZES;si++)
  for(kb=0;kb<2;kb++)
  for(ltb=0;ltb<(int)(sizeof(ltbloops)/sizeof(ltbloops[0]));ltb++)
  for(gb=0;gb<3;gb++)
  for(q=0;q<2;q++)
  for(qp=0;qp<8;qp++)
  for(sk=0;sk<2;sk++)
  for(eqpre=0;eqpre<5;eqpre++)
  for(ef=0;ef<2;ef++)
  for(lpo=0;lpo<2;lpo++)
  for(bd=0;bd<3;bd++)
  for(sa=0;sa<2;sa++)
  for(lr=0;lr<2;lr++)
  for(gj=0;gj<2;gj++)
  for(ew=0;ew<2;ew++)
  for(urr=0;urr<2;urr++) {
    int probsize=sizes[si], ueq=(cls==0), eq=(cls!=2), guideparam=(ltb ? 1 : 0);
    int restricted=(kb || guideparam), nold, nnew, sold=-1, snew=-1;
    /* the facts that make_auto_guide can give together */
    if (!ueq && (eqpre || bd || lr || gj || ew)) continue;
    if (ueq && (ef || sa || urr)) continue;
    if (!eq && (lpo || ef || urr)) continue;
    if ((ef && probsize>=50) || (sa && probsize<50)) continue;
    if (restricted && (eqpre || ef || lpo || bd || sa || lr || gj || ew || urr)) continue;
    if (gb==2 && (lpo || bd || sa || lr || gj || ew || urr)) continue;
    if (sk!=(probsize>50)) continue;
#ifdef __EMSCRIPTEN__
    /* the browser build writes its one list in the first block written; the
       LTB mode (the guide LTBSPECIAL of the LTB driver, which forks) is not
       in that build */
    if (ltb) continue;
#endif
    f.probsize=probsize; f.eq=eq; f.ueq=ueq; f.kb=kb; f.guideparam=guideparam;
    f.queryok=q; f.qp1ok=qp&1; f.qp2ok=(qp>>1)&1; f.qp3ok=(qp>>2)&1; f.sineok=sk;
    f.eqpre=eqpre; f.eqpre_feq=ef; f.lpo=lpo; f.bd=bd; f.sine_auto=sa; f.longrun=lr; f.gjrun=gj;
    f.eqwrun=ew; f.urr_auto=urr; f.ordinary_fo=(!ueq && !kb && guideparam!=1); f.ground_block=gb;
    f.min_loop=ltbloops[ltb][0]; f.max_loop=ltbloops[ltb][1];
    f.start_dsecs=(probsize>500000 ? 50 : 1); f.iterations=5;
    if (mode==4) {
      wr_compactstrats=0; nold=make_auto_runs(bufold,0,BUFSIZE,&f,ground_mark,NULL,&sold);
      wr_compactstrats=1; nnew=make_auto_runs(bufnew,0,BUFSIZE,&f,ground_mark,NULL,&snew);
      if (runs_of(bufold,nold) && !runs_of(bufnew,nnew)) noruns++;
    } else {
      nold=old_make_auto_runs(bufold,0,BUFSIZE,&f,ground_mark,NULL,&sold);
      nnew=make_auto_runs(bufnew,0,BUFSIZE,&f,ground_mark,NULL,&snew);
    }
    points++;
    int bad;
    if (mode==0) bad=(nold!=nnew || sold!=snew || memcmp(bufold,bufnew,nold));
    else if (mode==3) bad=!is_subset(bufold,nold,bufnew,nnew);
    else if (mode==4) bad=!is_deletion(bufold,nold,sold,bufnew,nnew,snew);
    else {
      int kept_before, nk=remove_repeats(bufold,nold,sold,&kept_before);
      int before_new=(snew<0 ? -1 : runs_before(bufnew,snew));
      if (sold<0) kept_before=-1;
      bad=(kept_before!=before_new);
      if (mode==1) bad=bad || nk!=nnew || memcmp(bufkept,bufnew,nk);
      else bad=bad || !same_sets(bufkept,nk,bufnew,nnew);
      memcpy(bufold,bufkept,nk); nold=nk;
    }
    if (bad) {
      diffs++;
      if (diffs<=5) {
        int k=0;
        while (k<nold && k<nnew && bufold[k]==bufnew[k]) k++;
        while (k>0 && bufold[k-1]!='\n') k--;
        printf("differs: cls %d size %d kb %d ltb %d gb %d q %d qp %d eqpre %d ef %d lpo %d bd %d sa %d lr %d gj %d ew %d urr %d\n",
               cls,probsize,kb,ltb,gb,q,qp,eqpre,ef,lpo,bd,sa,lr,gj,ew,urr);
        printf("  old: %.300s\n  new: %.300s\n",bufold+k,bufnew+k);
        if (verbose) printf("old:\n%.*s\nnew:\n%.*s\n",nold,bufold,nnew,bufnew);
      }
    }
  }
  printf("points %ld, differ %ld\n",points,diffs);
  if (mode==4) printf("points where the key leaves no run: %ld\n",noruns);
  return diffs ? 1 : 0;
}
