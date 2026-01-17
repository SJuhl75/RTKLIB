/*------------------------------------------------------------------------------
* rtksvr.c : rtk server functions
*
*          Copyright (C) 2007-2020 by T.TAKASU, All rights reserved.
*
* options : -DWIN32    use WIN32 API
*
* version : $Revision:$ $Date:$
* history : 2009/01/07  1.0  new
*           2009/06/02  1.1  support glonass
*           2010/07/25  1.2  support correction input/log stream
*                            supoort online change of output/log streams
*                            supoort monitor stream
*                            added api:
*                                rtksvropenstr(),rtksvrclosestr()
*                            changed api:
*                                rtksvrstart()
*           2010/08/25  1.3  fix problem of ephemeris time inversion (2.4.0_p6)
*           2010/09/08  1.4  fix problem of ephemeris and ssr squence upset
*                            (2.4.0_p8)
*           2011/01/10  1.5  change api: rtksvrstart(),rtksvrostat()
*           2011/06/21  1.6  fix ephemeris handover problem
*           2012/05/14  1.7  fix bugs
*           2013/03/28  1.8  fix problem on lack of glonass freq number in raw
*                            fix problem on ephemeris with inverted toe
*                            add api rtksvrfree()
*           2014/06/28  1.9  fix probram on ephemeris update of beidou
*           2015/04/29  1.10 fix probram on ssr orbit/clock inconsistency
*           2015/07/31  1.11 add phase bias (fcb) correction
*           2015/12/05  1.12 support opt->pppopt=-DIS_FCB
*           2016/07/01  1.13 support averaging single pos as base position
*           2016/07/31  1.14 fix bug on ion/utc parameters input
*           2016/08/20  1.15 support api change of sendnmea()
*           2016/09/18  1.16 fix server-crash with server-cycle > 1000
*           2016/09/20  1.17 change api rtksvrstart()
*           2016/10/01  1.18 change api rtksvrstart()
*           2016/10/04  1.19 fix problem to send nmea of single solution
*           2016/10/09  1.20 add reset-and-single-sol mode for nmea-request
*           2017/04/11  1.21 add rtkfree() in rtksvrfree()
*           2020/11/30  1.22 add initializing svr->nav in rtksvrinit()
*                            allocate double size ephemeris in rtksvrinit()
*                            handle multiple ephemeris sets in updatesvr()
*                            use API sat2freq() to get carrier frequency
*                            use integer types in stdint.h
*-----------------------------------------------------------------------------*/
#include "rtklib.h"
/* #include "chrony.h"	/  2021-01-05 Added Chrony Integration by S. Juhl */
#include <json.h>	/* 2022-01-16 Added JSON Output by S. Juhl	  */

#define MIN_INT_RESET   30000   /* mininum interval of reset command (ms) */

/* Externally Defined Routines */
extern double vincenty(double lat1, double lon1, double lat2, double lon2);
extern double T_cval(int nu, double pr);

/* write solution header to output stream ------------------------------------*/
static void writesolhead(stream_t *stream, const solopt_t *solopt, const prcopt_t *prcopt)
{
  if (solopt->posf == SOLF_NMEA || solopt->posf == SOLF_STAT || solopt->posf==SOLF_GSIF)
    return;

  uint8_t buff[MAXSOLMSG + 1];

  if (solopt->outhead) {
    if (!*solopt->prog) {
      int n = snprintf((char *)buff, sizeof(buff), "%s program   : RTKLIB ver.%s %s\n", COMMENTH, VER_RTKLIB, PATCH_LEVEL);
      if (n < sizeof(buff)) strwrite(stream, buff, n);
    } else {
      int n = snprintf((char *)buff, sizeof(buff), "%s program   : %s\n", COMMENTH, solopt->prog);
      if (n < sizeof(buff)) strwrite(stream, buff, n);
    }
  }

  if (solopt->outopt) {
    int n = outprcopts(buff, prcopt);
    strwrite(stream, buff, n);
  }

  if (solopt->outhead || solopt->outopt) {
    int n = snprintf((char *)buff, sizeof(buff), "%s\n", COMMENTH);
    if (n < sizeof(buff)) strwrite(stream, buff, n);
  }

  int n = outsolheads(buff, solopt);
  strwrite(stream,buff,n);
}
/* save output buffer --------------------------------------------------------*/
// The caller is expected to hold the rtksvr lock.
static void saveoutbuf(rtksvr_t *svr, uint8_t *buff, int n, int index)
{
    n=n<svr->buffsize-svr->nsb[index]?n:svr->buffsize-svr->nsb[index];
    memcpy(svr->sbuf[index]+svr->nsb[index],buff,n);
    svr->nsb[index]+=n;
}
void json_object_array_append(json_object *dest, json_object *src) {
    int i;
    int src_size = json_object_array_length(src);
    for (i = 0; i < src_size; ++i) {
        json_object *src_item = json_object_array_get_idx(src, i);
        json_object_get(src_item); // increment reference count
        json_object_array_add(dest, src_item); // add to dest array
    }
}

/* write solution to output stream -------------------------------------------*/
static void writesol(rtksvr_t *svr, int index)
{
    solopt_t solopt=solopt_default;
    uint8_t buff[MAXSOLMSG+1];
    int i,n;

    
    const char *sol[]={"none","fix","float","SBAS","DGPS","single","PPP",""};
    double azel[MAXSAT*2];
    double dmajor,HPL,VPL;
    double dop[5]={0};
    double sx,sy,sz,sdxy,sdyz,sdzx,R95,RNF;
    double vbl,unc,pos[3],posb[3],vvvv;
    double vincdist;
    int rtkstat,j,m;    tracet(4,"writesol: index=%d\n",index);

    for (i=0;i<2;i++) {

        if (svr->solopt[i].posf==SOLF_STAT) {
            /* output solution status */
            rtksvrlock(svr);
            n=rtkoutstat(&svr->rtk,svr->solopt[i].sstat,(char *)buff);
            rtksvrunlock(svr);
        }
        else {
            /* output solution */
            n=outsols(buff,&svr->rtk.sol,svr->rtk.rb,svr->solopt+i);
        }
        strwrite(svr->stream+i+3,buff,n);

        /* save output buffer */
        rtksvrlock(svr);
        saveoutbuf(svr,buff,n,i);
        rtksvrunlock(svr);

        /* output extended solution */
        n=outsolexs(buff,&svr->rtk.sol,svr->rtk.ssat,svr->solopt+i);
        strwrite(svr->stream+i+3,buff,n);

        /* save output buffer */
        rtksvrlock(svr);
        saveoutbuf(svr,buff,n,i);
        rtksvrunlock(svr);
    }
    /* output solution to monitor port */
    if (svr->moni) {
        n=outsols(buff,&svr->rtk.sol,svr->rtk.rb,&solopt);
        strwrite(svr->moni,buff,n);
    }
    /* NOTE TBD ADD JSON Output */
    if (*svr->jsonpath) {
        rtkstat=svr->rtk.sol.stat;  /* fprintf(stderr,"STAT: %s \n",rtkstat,sol[rtkstat]); */
        json_object *rtkstatus = json_object_new_string(sol[rtkstat]);	/* Solution Type */

        json_object *jecefx = json_object_new_double(svr->rtk.sol.rr[0]);
        json_object *jecefy = json_object_new_double(svr->rtk.sol.rr[1]);
        json_object *jecefz = json_object_new_double(svr->rtk.sol.rr[2]);

        json_object *jecefxa  = json_object_new_array();	/* Creating a json array*/
        json_object *jecefya  = json_object_new_array();	/* Creating a json array*/
        json_object *jecefza  = json_object_new_array();	/* Creating a json array*/
        json_object * ecefobj = json_object_new_object();  	/* Creating a json object*/

        json_object_object_add(ecefobj,"X", jecefx); 		/* Form the json object*/
        json_object_object_add(ecefobj,"Y", jecefy); 		/* Form the json object*/
        json_object_object_add(ecefobj,"Z", jecefz); 		/* Form the json object*/

        sx = sqrt(svr->rtk.sol.qr[0]);
        sy = sqrt(svr->rtk.sol.qr[1]);
        sz = sqrt(svr->rtk.sol.qr[2]);
        sdxy,sdyz,sdzx = sqrt(svr->rtk.sol.qr[3]),sqrt(svr->rtk.sol.qr[4]),sqrt(svr->rtk.sol.qr[5]);
        RNF=(double)2.0789*2*(62*sy+56*sx);			/* 2σ = 95,45% [cm] Calculation of R95 according to Novatel APN-029 GPS Position Accuracy Measures */

        for (j=m=0;j<MAXSAT;j++) {
            if (svr->rtk.opt.mode==PMODE_SINGLE&&!svr->rtk.ssat[j].vs) continue;
            if (svr->rtk.opt.mode!=PMODE_SINGLE&&!svr->rtk.ssat[j].vsat[0]) continue;
            azel[  m*2]=svr->rtk.ssat[j].azel[0];
            azel[1+m*2]=svr->rtk.ssat[j].azel[1];
            m++;
        }
        dops(m,azel,0.0,dop);

        json_object *gdop = json_object_new_double(dop[0]);
        json_object *pdop = json_object_new_double(dop[1]);
        json_object *hdop = json_object_new_double(dop[2]);
        json_object *vdop = json_object_new_double(dop[3]);
        json_object *tdop = json_object_new_double(dop[4]);
        json_object *rnf  = json_object_new_double(RNF);
        json_object *nsat = json_object_new_int(svr->rtk.sol.ns);
        json_object *latsd = json_object_new_double(svr->rtk.Pa?sqrt(svr->rtk.Pa[0]+svr->rtk.Pa[1+1*svr->rtk.na]):0);
        json_object *horsd = json_object_new_double(svr->rtk.Pa?sqrt(svr->rtk.Pa[2+2*svr->rtk.na]):0);
        json_object * dopsobj = json_object_new_object();  	/* Creating a json object*/
        json_object_object_add(dopsobj,"GDOP", gdop); 		/* Form the json object*/
        json_object_object_add(dopsobj,"PDOP", pdop); 		/* Form the json object*/
        json_object_object_add(dopsobj,"HDOP", hdop); 		/* Form the json object*/
        json_object_object_add(dopsobj,"VDOP", vdop); 		/* Form the json object*/
        json_object_object_add(dopsobj,"TDOP", tdop); 		/* Form the json object*/
        json_object_object_add(dopsobj,"R95", rnf); 		/* Form the json object*/
        json_object_object_add(dopsobj,"NSAT", nsat); 		/* Form the json object*/
        json_object_object_add(dopsobj,"LATSD", latsd); 	/* Form the json object*/
        json_object_object_add(dopsobj,"HORSD", horsd); 	/* Form the json object*/

        /* Compute the WAAS protections levels as defined in Appendix J of the WAAS MOPS:
         * RTCA DO-229D, Minimum operational performance standards [MOPS] for global
         * positioning system/wide area augmentation system [WAAS] airborne equipment,
         * RTCA inc, December 13, 2006
         *
         * Slides     https://geod.bme.hu/sites/default/files/page/ea_v05.pdf 
         * Background https://web.stanford.edu/group/scpnt/gpslab/pubs/papers/integrity.pdf
         * Spec       https://www.gps.gov/technical/ps/2020-civil-monitoring-performance-specification.pdf */
        dmajor=(double)sqrt((svr->rtk.sol.qr[0]+svr->rtk.sol.qr[1])/2+sqrt((svr->rtk.sol.qr[0]-svr->rtk.sol.qr[1])/2+svr->rtk.sol.qr[3]*svr->rtk.sol.qr[3]));
        HPL=(double)6*dmajor; VPL=(double)5.33*sqrt(svr->rtk.sol.qr[2]);	/* vt_printf(vt,"%-28s: %.2f/%.2f\n","RTCA MOPS DO-229-C HPL/VPL",HPL,VPL);*/

        json_object *hpl = json_object_new_double(HPL);
        json_object *vpl = json_object_new_double(VPL);
        json_object * mopsobj = json_object_new_object();  	/* Creating a json object*/
        json_object_object_add(mopsobj,"HPL", hpl); 		/* Form the json object*/
        json_object_object_add(mopsobj,"VPL", vpl); 		/* Form the json object*/

        if (norm(svr->rtk.sol.rr,3)>0.0) ecef2pos(svr->rtk.sol.rr,pos ); else pos[0] = pos[1]= pos[2]=0.0;
        if (norm(svr->rtk.rb,3)>0.0) 	 ecef2pos(svr->rtk.rb,    posb); else posb[0]=posb[1]=posb[2]=0.0;
        if (norm(svr->rtk.sol.rr,3)>0.0 && norm(svr->rtk.rb,3)>0.0) {
            vbl=1000*vincenty(pos[0],pos[1],posb[0],posb[1]);
            unc=1000*T_cval(svr->rtk.bl.nmax-1,0.95)*svr->rtk.bl.sl[3]/sqrt(svr->rtk.bl.nmax);
        } 
        json_object *basel = json_object_new_double(vbl);
        json_object *blunc = json_object_new_double(unc);
        json_object * blobj = json_object_new_object();  	/* Creating a json object*/
        json_object_object_add(blobj,"length", basel); 		/* Form the json object*/
        json_object_object_add(blobj,"unc",    blunc); 		/* Form the json object*/

        json_object * jobj = json_object_new_object();  	/* Creating a json object*/

        json_object_object_add(jobj,"Status", rtkstatus); /*Form the json object*/
        if (rtkstat >0) {
            json_object_object_add(jobj,"ECEF", ecefobj); /*Form the json object*/
            json_object_object_add(jobj,"DOP", dopsobj); /*Form the json object*/
            json_object_object_add(jobj,"MOPS", mopsobj); /*Form the json object*/
            json_object_object_add(jobj,"BASELINE", blobj); /*Form the json object*/
        }
        /*Now printing the json object*/
        /*fprintf(stderr,"The json object created: %s\n",json_object_to_json_string(jobj));*/
        
        FILE *fptr;				// creating file pointer to work with files
        fptr = fopen(svr->jsonpath, "w");	// opening file in writing mode

        // exiting program 
        if (fptr == NULL) {
            printf("Error!");
            exit(1);
        }
        fprintf(fptr, "%s", json_object_to_json_string_ext(jobj, JSON_C_TO_STRING_SPACED | JSON_C_TO_STRING_PRETTY)); 
        fclose(fptr);

    }
    /* save solution buffer */
    if (svr->nsol<MAXSOLBUF) {
        rtksvrlock(svr);
        svr->solbuf[svr->nsol++]=svr->rtk.sol;
        rtksvrunlock(svr);
    }
}
/* update glonass frequency channel number in raw data struct ----------------*/
static void update_glofcn(rtksvr_t *svr)
{
    int i,j,sat,frq;

    for (i=0;i<MAXPRNGLO;i++) {
        sat=satno(SYS_GLO,i+1);

        for (j=0,frq=-999;j<3;j++) {
            if (svr->raw[j].nav.geph[i].sat!=sat) continue;
            frq=svr->raw[j].nav.geph[i].frq;
        }
        if (frq<-7||frq>6) continue;

        for (j=0;j<3;j++) {
            if (svr->raw[j].nav.geph[i].sat==sat) continue;
            svr->raw[j].nav.geph[i].sat=sat;
            svr->raw[j].nav.geph[i].frq=frq;
        }
    }
}
/* update observation data ---------------------------------------------------*/
static void update_obs(rtksvr_t *svr, obs_t *obs, int index, int iobs)
{
    int i,n=0,sat,sys;

        if (iobs<MAXOBSBUF) {
            for (i=0;i<obs->n;i++) {
            sat=obs->data[i].sat;
            sys=satsys(sat,NULL);
            if (svr->rtk.opt.exsats[sat-1]==1||!(sys&svr->rtk.opt.navsys)) {
                continue;
            }
                svr->obs[index][iobs].data[n]=obs->data[i];
                svr->obs[index][iobs].data[n++].rcv=index+1;
            }
            svr->obs[index][iobs].n=n;
            sortobs(&svr->obs[index][iobs]);
        }
        svr->nmsg[index][0]++;
    }
/* update ephemeris ----------------------------------------------------------*/
static void update_eph(rtksvr_t *svr, nav_t *nav, int ephsat, int ephset,
                       int index)
{
    eph_t *eph1,*eph2,*eph3;
    int prn;

    if (satsys(ephsat,&prn)!=SYS_GLO) {
            if (!svr->navsel||svr->navsel==index+1) {
            /* svr->nav.eph={current_set1,current_set2,prev_set1,prev_set2} */
            eph1=nav->eph+ephsat-1+MAXSAT*ephset;         /* received */
            eph2=svr->nav.eph+ephsat-1+MAXSAT*ephset;     /* current */
            eph3=svr->nav.eph+ephsat-1+MAXSAT*(2+ephset); /* previous */
                if (eph2->ttr.time==0||
                    (eph1->iode!=eph3->iode&&eph1->iode!=eph2->iode)||
                    (timediff(eph1->toe,eph3->toe)!=0.0&&
                 timediff(eph1->toe,eph2->toe)!=0.0)||
                (timediff(eph1->toc,eph3->toc)!=0.0&&
                 timediff(eph1->toc,eph2->toc)!=0.0)) {
                *eph3=*eph2; /* current ->previous */
                *eph2=*eph1; /* received->current */
                }
            }
            svr->nmsg[index][1]++;
        }
    else {
           if (!svr->navsel||svr->navsel==index+1) {
               geph_t *geph1,*geph2,*geph3;
               geph1=nav->geph+prn-1;
               geph2=svr->nav.geph+prn-1;
               geph3=svr->nav.geph+prn-1+MAXPRNGLO;
               if (geph2->tof.time==0||
                   (geph1->iode!=geph3->iode&&geph1->iode!=geph2->iode)) {
                   *geph3=*geph2;
                   *geph2=*geph1;
                update_glofcn(svr);
               }
           }
           svr->nmsg[index][6]++;
    }
}
/* update sbas message -------------------------------------------------------*/
static void update_sbs(rtksvr_t *svr, sbsmsg_t *sbsmsg, int index)
{
    int i,sbssat=svr->rtk.opt.sbassatsel;

        if (sbsmsg&&(sbssat==sbsmsg->prn||sbssat==0)) {
        sbsmsg->rcv=index+1;
            if (svr->nsbs<MAXSBSMSG) {
                svr->sbsmsg[svr->nsbs++]=*sbsmsg;
            }
            else {
                for (i=0;i<MAXSBSMSG-1;i++) svr->sbsmsg[i]=svr->sbsmsg[i+1];
                svr->sbsmsg[i]=*sbsmsg;
            }
            sbsupdatecorr(sbsmsg,&svr->nav);
        }
        svr->nmsg[index][3]++;
    }
/* update ion/utc parameters -------------------------------------------------*/
static void update_ionutc(rtksvr_t *svr, nav_t *nav, int index)
{
        if (svr->navsel==0||svr->navsel==index+1) {
        matcpy(svr->nav.utc_gps,nav->utc_gps,8,1);
        matcpy(svr->nav.utc_glo,nav->utc_glo,8,1);
        matcpy(svr->nav.utc_gal,nav->utc_gal,8,1);
        matcpy(svr->nav.utc_qzs,nav->utc_qzs,8,1);
        matcpy(svr->nav.utc_cmp,nav->utc_cmp,8,1);
        matcpy(svr->nav.utc_irn,nav->utc_irn,9,1);
        matcpy(svr->nav.utc_sbs,nav->utc_sbs,4,1);
        matcpy(svr->nav.ion_gps,nav->ion_gps,8,1);
        matcpy(svr->nav.ion_gal,nav->ion_gal,4,1);
        matcpy(svr->nav.ion_qzs,nav->ion_qzs,8,1);
        matcpy(svr->nav.ion_cmp,nav->ion_cmp,8,1);
        matcpy(svr->nav.ion_irn,nav->ion_irn,8,1);
        }
        svr->nmsg[index][2]++;
    }
// Update antenna position ---------------------------------------------------
static void update_antpos(rtksvr_t *svr, int index) {
  sta_t *sta;
  if (svr->format[index] == STRFMT_RTCM2 || svr->format[index] == STRFMT_RTCM3) {
    sta = &svr->rtcm[index].sta;
  } else {
    sta = &svr->raw[index].sta;
  }
  if (index == 1 && svr->rtk.opt.refpos == POSOPT_RTCM) {
    // Update base station position.
    for (int i = 0; i < 3; i++) svr->rtk.rb[i] = sta->pos[i];
    tracet(2, "updated antenna index=%d position to %.4f %.4f %.4f\n", index, svr->rtk.rb[0], svr->rtk.rb[1], svr->rtk.rb[2]);
  }
  if (index == 0 && svr->rtk.opt.rovpos == POSOPT_RTCM &&
      (svr->rtk.opt.mode == PMODE_FIXED || svr->rtk.opt.mode == PMODE_PPP_FIXED)) {
    // Update rover fixed position.
    for (int i = 0; i < 3; i++) svr->rtk.opt.ru[i] = sta->pos[i];
    tracet(2, "updated antenna index=%d position to %.4f %.4f %.4f\n", index, svr->rtk.rb[0], svr->rtk.rb[1], svr->rtk.rb[2]);
  }

  // Antenna type and delta. These are updated independently of the antenna
  // marker position above when the anttype is "*".
  if (strcmp(svr->rtk.opt.anttype[index], "*") == 0) {
    if (sta->antdes[0] != '\0' && strcmp(svr->rtk.opt.pcvr[index].type, sta->antdes) != 0) {
      // Antenna type is to be set from the RTCM stream, and does not match
      // the current pcv_t type, so search for this pcv.
      pcv_t *pcv = searchpcv(0, sta->antdes, utc2gpst(timeget()), &svr->pcvsr);
      if (!pcv) {
        tracet(2, "antenna index=%d no '%s'\n", index, sta->antdes);
      } else {
        tracet(2, "updated antenna index=%d to '%s'\n", index, sta->antdes);
        svr->rtk.opt.pcvr[index] = *pcv;
      }
    }
    // Update the delta from the marker position to the antenna ARP, taking
    // into account the RCTM antenna height. This overrides any config delta
    // values which are ignored in this path.
    if (sta->deltype == 1) {  // XYZ
      // Convert to the antdel ENU, adding the height.
      // Need at least an approx position to map the delta.
      if (norm(sta->pos, 3) > 0.0) {
        double pos[3];
        ecef2pos(sta->pos, pos);
        ecef2enu(pos, sta->del, svr->rtk.opt.antdel[index]);
        svr->rtk.opt.antdel[index][2] += sta->hgt;
      }
    } else {  // ENU
      for (int i = 0; i < 3; i++) svr->rtk.opt.antdel[index][i] = sta->del[i];
      svr->rtk.opt.antdel[index][2] += sta->hgt;
    }
    tracet(2, "updated antenna index=%d delta to %.4f %.4f %.4f\n", index,
           svr->rtk.opt.antdel[index][0], svr->rtk.opt.antdel[index][1], svr->rtk.opt.antdel[index][2]);
  }
  svr->nmsg[index][4]++;
}
/* update ssr corrections ----------------------------------------------------*/
static void update_ssr(rtksvr_t *svr, int index)
{
    int i,sys,prn,iode;

        for (i=0;i<MAXSAT;i++) {
            if (!svr->rtcm[index].ssr[i].update) continue;

            /* check consistency between iods of orbit and clock */
        if (svr->rtcm[index].ssr[i].iod[0]!=svr->rtcm[index].ssr[i].iod[1]) {
            continue;
        }
            svr->rtcm[index].ssr[i].update=0;

            iode=svr->rtcm[index].ssr[i].iode;
            sys=satsys(i+1,&prn);

            /* check corresponding ephemeris exists */
            if (sys==SYS_GPS||sys==SYS_GAL||sys==SYS_QZS) {
                if (svr->nav.eph[i       ].iode!=iode&&
                    svr->nav.eph[i+MAXSAT].iode!=iode) {
                    continue;
                }
            }
            else if (sys==SYS_GLO) {
                if (svr->nav.geph[prn-1          ].iode!=iode&&
                    svr->nav.geph[prn-1+MAXPRNGLO].iode!=iode) {
                    continue;
                }
            }
            svr->nav.ssr[i]=svr->rtcm[index].ssr[i];
        }
        svr->nmsg[index][7]++;
    }

/* update ssr corrections ----------------------------------------------------*/
static void update_ssr_ion(rtksvr_t *svr, int index) {
    svr->nav.ssr_ion = svr->rtcm[index].ssr_ion;
}

/* update rtk server struct --------------------------------------------------*/
static void update_svr(rtksvr_t *svr, int ret, obs_t *obs, nav_t *nav,
                       int ephsat, int ephset, sbsmsg_t *sbsmsg, int index,
                       int iobs)
{
    tracet(4,"updatesvr: ret=%d ephsat=%d ephset=%d index=%d\n",ret,ephsat,
           ephset,index);

    if (ret==1) { /* observation data */
        update_obs(svr,obs,index,iobs);
    }
    else if (ret==2) { /* ephemeris */
        update_eph(svr,nav,ephsat,ephset,index);
    }
    else if (ret==3) { /* sbas message */
        update_sbs(svr,sbsmsg,index);
    }
    else if (ret==9) { /* ion/utc parameters */
        update_ionutc(svr,nav,index);
    }
    else if (ret==5) { /* antenna position */
        update_antpos(svr,index);
    }
    else if (ret==7) { /* dgps correction */
        svr->nmsg[index][5]++;
    }
    else if (ret==10) { /* ssr message */
        update_ssr(svr,index);
    }
    else if (ret == RETURN_CODE_DECODE_RTCM_SSR_ION) {
        update_ssr_ion(svr, index);
    }
    else if (ret==-1) { /* error */
        svr->nmsg[index][9]++;
    }
}
/* decode receiver raw/rtcm data ---------------------------------------------*/
static int decoderaw(rtksvr_t *svr, int index)
{
    obs_t *obs;
    nav_t *nav;
    sbsmsg_t *sbsmsg=NULL;
    int i,ret,ephsat,ephset,fobs=0;

    tracet(4,"decoderaw: index=%d\n",index);

    rtksvrlock(svr);

    for (i=0;i<svr->nb[index];i++) {

        /* input rtcm/receiver raw data from stream */
        if (svr->format[index]==STRFMT_RTCM2) {
            ret=input_rtcm2(svr->rtcm+index,svr->buff[index][i]);
            obs=&svr->rtcm[index].obs;
            nav=&svr->rtcm[index].nav;
            ephsat=svr->rtcm[index].ephsat;
            ephset=svr->rtcm[index].ephset;
        }
        else if (svr->format[index]==STRFMT_RTCM3) {
            ret=input_rtcm3(svr->rtcm+index,svr->buff[index][i]);
            if (svr->rtcm[index].nbyte_invalid!=0) {    /* If last message had error: */
                i-=svr->rtcm[index].nbyte_invalid-1;      /* rewind to last preamble+1 */
                i=i>=0?i:0;                         /* or beginning of buffer */
                trace(4,"rewind buff %3d bytes, i=%d\n",svr->rtcm[index].nbyte_invalid-1,i);
                svr->rtcm[index].nbyte_invalid=0;
            }
            obs=&svr->rtcm[index].obs;
            nav=&svr->rtcm[index].nav;
            ephsat=svr->rtcm[index].ephsat;
            ephset=svr->rtcm[index].ephset;
        }
        else {
            ret=input_raw(svr->raw+index,svr->format[index],svr->buff[index][i]);
            obs=&svr->raw[index].obs;
            nav=&svr->raw[index].nav;
            ephsat=svr->raw[index].ephsat;
            ephset=svr->raw[index].ephset;
            sbsmsg=&svr->raw[index].sbsmsg;
        }
#ifdef RTK_DISABLED /* record for receiving tick for debug */
        if (ret==1) {
            char tstr[40];
            trace(0,"%d %10d T=%s NS=%2d\n",index,tickget(),
                  time2str(obs->data[0].time,tstr,0),obs->n);
        }
#endif

    
                   bl,svr->rtk.sol.rr[0],svr->rtk.sol.rr[1],svr->rtk.sol.rr[2],
                   svr->rtk.rb[0],svr->rtk.rb[1],svr->rtk.rb[2]);
                sol_nmea.rr[i]+=svr->rtk.sol.rr[i+3]/vel*svr->bl_reset*0.8;
               sol_nmea.rr[2]);
            *r='\0';
            *tickreset=tick;
            for (i=0;i<3;i++) {
            free(nav);
            if (fobs<MAXOBSBUF) fobs++; else svr->prcout++;
            return;
            sscanf(r,"# %d",&period);
            strsendcmd(stream,msg);
            strsendcmd(svr->stream+1,svr->cmd_reset);
            tracet(1,"rinex clock file read error: %s\n",file);
            tracet(1,"sp3 file read error: %s\n",file);
            tracet(2,"send reset: bl=%.3f rr=%.3f %.3f %.3f rb=%.3f %.3f %.3f\n",
            update_cmr(&svr->raw[1],svr,obs);
            update_svr(svr,ret,obs,nav,ephsat,ephset,sbsmsg,index,fobs);
            while (*--r==' ') *r='\0'; /* delete tail spaces */
            }
        /* Apply Hatch Carrier Smoothing filter */
        /* correct phase bias (cyc) */
        /* observation data received */
        /* read rinex clock */
        /* read sp3 precise ephemeris */
        /* send reset command if baseline over threshold */
        /* set predicted position if velocity > 36km/h */
        /* update cmr rover observations cache */
        /* update precise clock */
        /* update precise ephemeris */
        /* update rtk server */
        bl=baseline_len(&svr->rtk);
        code=obs[i].code[j];
        dr[i]=rtk->sol.rr[i]-rtk->rb[i];
        for (q=p;;q++) if (*q=='\r'||*q=='\n'||*q=='\0') break;
        free(nav);
        if (!*q) break;
        if ((freq=sat2freq(obs[i].sat,code,nav))==0.0) continue;
        if ((r=strrchr(msg,'#'))) {
        if ((vel=norm(svr->rtk.sol.rr+3,3))>10.0) {
        if (*msg&&cycle%period==0) {
        if (bl>=svr->bl_reset&&(int)(tick-*tickreset)>MIN_INT_RESET) {
        if (nav->ne<=0) {
        if (norm(svr->rtk.sol.rr,3)<=0.0) return;
        if (period<=0) period=1000;
        if (readrnxc(file,nav)<=0) {
        if (ret==1) {
        if (ret>0) {
        if (svr->format[1]==STRFMT_CMR&&index==0&&ret==1) {
        if (svr->hatchep>0) csmooth(obs,svr->hatchep);
        if (svr->nav.pclk) free(svr->nav.pclk);
        if (svr->nav.peph) free(svr->nav.peph);
        matcpy(sol_nmea.rr,svr->nmeapos,3,1);
        matcpy(sol_nmea.rr,svr->rtk.sol.rr,3,1);
        n=(int)(q-p); strncpy(msg,p,n); msg[n]='\0';
        obs[i].L[j]-=nav->ssr[obs[i].sat-1].pbias[code-1]*freq/CLIGHT;
        period=0;
        readsp3(file,nav,0);
        return;
        rtksvrlock(svr);
        rtksvrunlock(svr);
        sol_nmea.stat=SOLQ_SINGLE;
        sol_nmea.time=utc2gpst(timeget());
        strcpy(svr->files[index],file);
        strsendnmea(svr->stream+1,&sol_nmea);
        svr->buff[index][nb-2]!='\r'||svr->buff[index][nb-1]!='\n') {
        svr->ftime[index]=utc2gpst(timeget());
        svr->nav.nc = nav->nc;
        svr->nav.ncmax = nav->ncmax;
        svr->nav.ne = nav->ne;
        svr->nav.nemax = nav->nemax;
        svr->nav.pclk=nav->pclk;
        svr->nav.peph=nav->peph;
        tracet(3,"send nmea: rr=%.3f %.3f %.3f\n",sol_nmea.rr[0],sol_nmea.rr[1],
        }
      return;
      trace(1, "decodefile: nav alloc failed\n");
     char tstr[64];
     const char *solst[]={"-","fix","float","SBAS","DGPS","single","PPP",""};
    /* check file path completed */
    char file[1024];
    char msg[1024],*r;
    char msg[128];
    const char *p=cmd,*q;
    double dr[3];
    double freq;
    double tt,td;
    double tt;
    double vel,bl;
    else if (svr->format[index]==STRFMT_RNXCLK) { /* precise clock */
    else if (svr->nmeareq==2) { /* single-solution mode */
    else if (svr->nmeareq==3) { /* reset-and-single-sol mode */
    for (i=0;i<3;i++) {
    for (i=0;i<n;i++) for (j=0;j<NFREQ;j++) {
    for (p=cmd;;p=q+1) {
    free(nav);
    gtime_t soltime;
    if (nav == NULL) {
    if (nb<=2||
    if (norm(rtk->sol.rr,3)<=0.0||norm(rtk->rb,3)<=0.0) return 0.0;
    if (svr->format[index]==STRFMT_SP3) { /* precise ephemeris */
    if (svr->nmeareq==1) { /* lat-lon-hgt mode */
    if (svr->stream[1].state!=1) return;
    int i,j,n,cycle,cputime;
    int i,j,n,fobs[3]={0},cycle,cputime,x;
    int i,j;
    int i;
    int n,period;
    int nb = svr->nb[index];
    nav_t *nav = (nav_t *)calloc(1, sizeof(nav_t));
    obs_t obs;
    obsd_t data[MAXOBS*2];
    return fobs;
    return norm(dr,3)*0.001; /* (km) */
    rtksvr_t *svr=(rtksvr_t *)arg;
    rtksvrlock(svr);
    rtksvrunlock(svr);
    sol_nmea.ns=10; /* Some servers don't like when ns = 0 */
    sol_t sol={{0}};
    sol_t sol_nmea={{0}};
    strncpy(file,(char *)svr->buff[index],nb-2); file[nb-2]='\0';
    svr->nb[index]=0;
    tracet(4,"decodefile: index=%d\n",index);
    uint32_t tick,ticknmea,tick1hz,tickreset;
    uint32_t tick=tickget();
    uint8_t *p,*q;
    uint8_t code;
    unsigned char *p,*q;
    unsigned int tick,ticknmea,tick1hz,tickreset;
    }
#else
#endif
#ifdef WIN32
/*    cpha_t cpha[MAXSAT*MAXFREQ];*/
/* baseline length -----------------------------------------------------------*/
/* carrier-phase bias (fcb) correction ---------------------------------------*/
/* decode download file ------------------------------------------------------*/
/* periodic command ----------------------------------------------------------*/
/* rtk server thread ---------------------------------------------------------*/
/* send nmea request to base/nrtk input stream -------------------------------*/
static DWORD WINAPI rtksvrthread(void *arg)
static double baseline_len(const rtk_t *rtk)
static void *rtksvrthread(void *arg)
static void corr_phase_bias(obsd_t *obs, int n, const nav_t *nav)
static void decodefile(rtksvr_t *svr, int index)
static void periodic_cmd(int cycle, const char *cmd, stream_t *stream)
static void send_nmea(rtksvr_t *svr, uint32_t *tickreset)
{
}    tracet(3,"rtksvrthread:\n");

    obsd_t *data = (obsd_t *)calloc(MAXOBS * 2, sizeof(obsd_t));
    if (data == NULL) {
      trace(1, "rtksvrthread: obsd_t alloc failed\n");
      return 0;
    }
    obs.data = data;
    obs.n = 0;
    obs.nmax = MAXOBS * 2;

    svr->state=1;
    svr->tick=tickget();
    ticknmea=tick1hz=svr->tick-1000;
    tickreset=svr->tick-MIN_INT_RESET;

    for (cycle=0;svr->state;cycle++) {
        tick=tickget();
        for (i=0;i<3;i++) {
            p=svr->buff[i]+svr->nb[i]; q=svr->buff[i]+svr->buffsize;

            /* read receiver raw/rtcm data from input stream */
            if ((n=strread(svr->stream+i,p,q-p))<=0) {
                continue;
            }
            /* write receiver raw/rtcm data to log stream */
            strwrite(svr->stream+i+5,p,n);
            svr->nb[i]+=n;

            /* save peek buffer */
            rtksvrlock(svr);
            n=n<svr->buffsize-svr->npb[i]?n:svr->buffsize-svr->npb[i];
            memcpy(svr->pbuf[i]+svr->npb[i],p,n);
            svr->npb[i]+=n;
            rtksvrunlock(svr);
        }
        int fobs[3]={0};
        for (i=0;i<3;i++) {
            if (svr->format[i]==STRFMT_SP3||svr->format[i]==STRFMT_RNXCLK) {
                /* decode download file */
                decodefile(svr,i);
            }
            else {
                /* decode receiver raw/rtcm data */
                fobs[i]=decoderaw(svr,i);
                if (1==i&&svr->rtcm[1].staid>0) sol.refstationid=svr->rtcm[1].staid;
            }
        }
        /* averaging single base pos */
        if (fobs[1]>0&&svr->rtk.opt.refpos==POSOPT_SINGLE) {
            if ((svr->rtk.opt.maxaveep<=0||svr->nave<svr->rtk.opt.maxaveep)&&
                pntpos(svr->obs[1][0].data,svr->obs[1][0].n,&svr->nav,
                       &svr->rtk.opt,&sol,NULL,NULL,msg)) {
                svr->nave++;
                for (i=0;i<3;i++) {
                    svr->rb_ave[i]+=(sol.rr[i]-svr->rb_ave[i])/svr->nave;
                }
            }
            for (i=0;i<3;i++) svr->rtk.opt.rb[i]=svr->rb_ave[i];
        }
        for (i=0;i<fobs[0];i++) { /* for each rover observation data */
            obs.n=0;
            for (j=0;j<svr->obs[0][i].n&&obs.n<MAXOBS*2;j++) {
                obs.data[obs.n++]=svr->obs[0][i].data[j];
            }
            for (j=0;j<svr->obs[1][0].n&&obs.n<MAXOBS*2;j++) {
                obs.data[obs.n++]=svr->obs[1][0].data[j];
            }
            /* carrier phase bias correction */
            if (!strstr(svr->rtk.opt.pppopt,"-DIS_FCB")) {
                corr_phase_bias(obs.data,obs.n,&svr->nav);
            }
            /* rtk positioning */
            rtksvrlock(svr);
            rtkpos(&svr->rtk,obs.data,obs.n,&svr->nav);
            rtksvrunlock(svr);

            
                
                   NOTE Delta obs.data[0] & svr->rtk.sol.time ~ 0,002s             	
                   NOTE for each rover observation data = immer EIN Durchlauf!	*/
                /* Objective: Calculate time offset and send to chrony socket 
                /* adjust current time */
                /* write solution */
                timeset(gpst2utc(timeadd(svr->rtk.sol.time,tt)));
                timeset(gpst2utc(timeadd(svr->rtk.sol.time,tt))); 	/* RTC should be adjusted by chrony deamon _ONLY_!? */
                tt=(int)(tickget()-tick)/1000.0+DTTOL;
                tt=(int)(tickget()-tick)/1000.0+DTTOL;			/* default: 0.025 */
                upd_chrony(soltime,tick,0);				/* reference link to chrony.c			*/
                writesol(svr,i);
            if (svr->rtk.sol.stat!=SOLQ_NONE) {
            }
/*                soltime=gpst2utc(timeadd(svr->rtk.sol.time,tt));
/* DONE       printf("float=%d fixed=%d amb=%d nsol=%d so=%ld mode=%s\n",svr->rtk.nx, svr->rtk.na, svr->rtk.nb_ar, svr->nsol,sizeof(svr->rtk.sol),solst[svr->rtk.sol.stat]);*/
/* DONE     soltime=gpst2utc(timeadd(obs.data[0].eventime,tt)); */
            if ((int)(tickget()-tick)>=svr->cycle) {
                svr->prcout+=fobs[0]-i-1;
            }
        }

        /* send null solution if no solution (1hz) */
        if (svr->rtk.sol.stat==SOLQ_NONE&&(int)(tick-tick1hz)>=1000) {
            writesol(svr,0);
            tick1hz=tick;
        }
        /* write periodic command to input stream */
        for (i=0;i<3;i++) {
            periodic_cmd(cycle*svr->cycle,svr->cmds_periodic[i],svr->stream+i);
        }
        /* send nmea request to base/nrtk input stream */
        if (svr->nmeacycle>0&&(int)(tick-ticknmea)>=svr->nmeacycle) {
            send_nmea(svr,&tickreset);
            ticknmea=tick;
        }
        if ((cputime=(int)(tickget()-tick))>0) svr->cputime=cputime;

        /* sleep until next cycle */
        sleepms(svr->cycle-cputime);
    }
    free(data);
    for (i=0;i<MAXSTRRTK;i++) strclose(svr->stream+i);
    for (i=0;i<3;i++) {
        svr->nb[i]=svr->npb[i]=0;
        free(svr->buff[i]); svr->buff[i]=NULL;
        free(svr->pbuf[i]); svr->pbuf[i]=NULL;
        free_raw (svr->raw +i);
        free_rtcm(svr->rtcm+i);
    }
    for (i=0;i<2;i++) {
        svr->nsb[i]=0;
        free(svr->sbuf[i]); svr->sbuf[i]=NULL;
    }
    return 0;
}
/* initialize rtk server -------------------------------------------------------
* initialize rtk server
* args   : rtksvr_t *svr    IO rtk server
* return : status (0:error,1:ok)
*-----------------------------------------------------------------------------*/
extern int rtksvrinit(rtksvr_t *svr)
{
    gtime_t time0={0};
    sol_t  sol0 ={{0}};
    eph_t  eph0 ={0,-1,-1};
    seph_t seph0={0};
    int i,j;

    tracet(3,"rtksvrinit:\n");

    svr->state=svr->cycle=svr->nmeacycle=svr->nmeareq=0;
    for (i=0;i<3;i++) svr->nmeapos[i]=0.0;
    svr->buffsize=0;
    for (i=0;i<3;i++) svr->format[i]=0;
    for (i=0;i<2;i++) svr->solopt[i]=solopt_default;
    svr->navsel=svr->nsbs=svr->nsol=0;
    rtkinit(&svr->rtk,&prcopt_default);
    for (i=0;i<3;i++) svr->nb[i]=0;
    for (i=0;i<2;i++) svr->nsb[i]=0;
    for (i=0;i<3;i++) svr->npb[i]=0;
    for (i=0;i<3;i++) svr->buff[i]=NULL;
    for (i=0;i<2;i++) svr->sbuf[i]=NULL;
    for (i=0;i<3;i++) svr->pbuf[i]=NULL;
    for (i=0;i<MAXSOLBUF;i++) svr->solbuf[i]=sol0;
    for (i=0;i<3;i++) for (j=0;j<10;j++) svr->nmsg[i][j]=0;
    for (i=0;i<3;i++) svr->ftime[i]=time0;
    for (i=0;i<3;i++) svr->files[i][0]='\0';
    svr->moni=NULL;
    svr->tick=0;
    svr->thread=0;
    svr->cputime=svr->prcout=svr->nave=0;
    for (i=0;i<3;i++) svr->rb_ave[i]=0.0;

    memset(&svr->nav,0,sizeof(nav_t));
    memset(&svr->obs,0,sizeof(svr->obs));
    if (!(svr->nav.eph =(eph_t  *)malloc(sizeof(eph_t )*MAXSAT*4 ))||
        !(svr->nav.seph=(seph_t *)malloc(sizeof(seph_t)*NSATSBS*2))) {
        tracet(1,"rtksvrinit: malloc error\n");
        rtksvrfree(svr);
        return 0;
    }
    for (i=0;i<MAXSAT*4 ;i++) svr->nav.eph [i]=eph0;
    for (i=0;i<NSATSBS*2;i++) svr->nav.seph[i]=seph0;
    svr->nav.n =svr->nav.nmax =MAXSAT *4;
    svr->nav.ns=svr->nav.nsmax=NSATSBS*2;

    for (i=0;i<3;i++) for (j=0;j<MAXOBSBUF;j++) {
        if (!(svr->obs[i][j].data=(obsd_t *)malloc(sizeof(obsd_t)*MAXOBS))) {
            tracet(1,"rtksvrinit: malloc error\n");
            rtksvrfree(svr);
            return 0;
        }
    }
    for (i=0;i<3;i++) {
        memset(svr->raw +i,0,sizeof(raw_t ));
        memset(svr->rtcm+i,0,sizeof(rtcm_t));
    }
    for (i=0;i<MAXSTRRTK;i++) strinit(svr->stream+i);

    for (i=0;i<3;i++) *svr->cmds_periodic[i]='\0';
    *svr->cmd_reset='\0';
    svr->bl_reset=10.0;
    rtklib_initlock(&svr->lock);

    return 1;
}
/* free rtk server -------------------------------------------------------------
* free rtk server
* args   : rtksvr_t *svr    IO rtk server
* return : none
*-----------------------------------------------------------------------------*/
extern void rtksvrfree(rtksvr_t *svr)
{
    int i,j;

    free(svr->nav.eph );
    free(svr->nav.geph);
    free(svr->nav.seph);
    for (i=0;i<3;i++) for (j=0;j<MAXOBSBUF;j++) {
        free(svr->obs[i][j].data);
    }
    rtkfree(&svr->rtk);
}
/* lock/unlock rtk server ------------------------------------------------------
* lock/unlock rtk server
* args   : rtksvr_t *svr    IO rtk server
* return : status (1:ok 0:error)
*-----------------------------------------------------------------------------*/
extern void rtksvrlock  (rtksvr_t *svr) {rtklib_lock  (&svr->lock);}
extern void rtksvrunlock(rtksvr_t *svr) {rtklib_unlock(&svr->lock);}

/* start rtk server ------------------------------------------------------------
* start rtk server thread
* args   : rtksvr_t *svr    IO rtk server
*          int     cycle    I  server cycle (ms)
*          int     buffsize I  input buffer size (bytes)
*          int     *strs    I  stream types (STR_???)
*                              types[0]=input stream rover
*                              types[1]=input stream base station
*                              types[2]=input stream correction
*                              types[3]=output stream solution 1
*                              types[4]=output stream solution 2
*                              types[5]=log stream rover
*                              types[6]=log stream base station
*                              types[7]=log stream correction
*          char    *paths   I  input stream paths
*          int     *format  I  input stream formats (STRFMT_???)
*                              format[0]=input stream rover
*                              format[1]=input stream base station
*                              format[2]=input stream correction
*          int     navsel   I  navigation message select
*                              (0:rover,1:base,2:ephem,3:all)
*          char    **cmds   I  input stream start commands
*                              cmds[0]=input stream rover (NULL: no command)
*                              cmds[1]=input stream base (NULL: no command)
*                              cmds[2]=input stream corr (NULL: no command)
*          char    **cmds_periodic I input stream periodic commands
*                              cmds[0]=input stream rover (NULL: no command)
*                              cmds[1]=input stream base (NULL: no command)
*                              cmds[2]=input stream corr (NULL: no command)
*          char    **rcvopts I receiver options
*                              rcvopt[0]=receiver option rover
*                              rcvopt[1]=receiver option base
*                              rcvopt[2]=receiver option corr
*          int     nmeacycle I nmea request cycle (ms) (0:no request)
*          int     nmeareq  I  nmea request type
*                              (0:no,1:base pos,2:single sol,3:reset and single)
*          double *nmeapos  I  transmitted nmea position (ecef) (m)
*          prcopt_t *prcopt I  rtk processing options
*          solopt_t *solopt I  solution options
*                              solopt[0]=solution 1 options
*                              solopt[1]=solution 2 options
*          stream_t *moni   I  monitor stream (NULL: not used)
*          char   *errmsg   O  error message
* return : status (1:ok 0:error)
*-----------------------------------------------------------------------------*/
extern int rtksvrstart(rtksvr_t *svr, int cycle, int buffsize, int *strs,
                       const char **paths, int *formats, int navsel, const char **cmds,
                       const char **cmds_periodic, const char **rcvopts, int nmeacycle,
                       int nmeareq, const double *nmeapos, prcopt_t *prcopt,
                       solopt_t *solopt, stream_t *moni, char *errmsg)
{
    gtime_t time,time0={0};
    int i,j,rw;

    tracet(3,"rtksvrstart: cycle=%d buffsize=%d navsel=%d nmeacycle=%d nmeareq=%d\n",
           cycle,buffsize,navsel,nmeacycle,nmeareq);

    if (svr->state) {
        sprintf(errmsg,"server already started");
        return 0;
    }
    strinitcom();
    svr->cycle=cycle>1?cycle:1;
    svr->nmeacycle=nmeacycle>1000?nmeacycle:1000;
    svr->nmeareq=nmeareq;
    for (i=0;i<3;i++) svr->nmeapos[i]=nmeapos[i];
    svr->buffsize=buffsize>4096?buffsize:4096;
    for (i=0;i<3;i++) svr->format[i]=formats[i];
    svr->navsel=navsel;
    svr->nsbs=0;
    svr->nsol=0;
    svr->prcout=0;
    svr->hatchep=0;
    rtkfree(&svr->rtk);
    rtkinit(&svr->rtk,prcopt);

    if (prcopt->initrst) { /* init averaging pos by restart */
        svr->nave=0;
        for (i=0;i<3;i++) svr->rb_ave[i]=0.0;
    }
    for (i=0;i<3;i++) { /* input/log streams */
        svr->nb[i]=svr->npb[i]=0;
        if (!(svr->buff[i]=(uint8_t *)malloc(buffsize))||
            !(svr->pbuf[i]=(uint8_t *)malloc(buffsize))) {
            tracet(1,"rtksvrstart: malloc error\n");
            sprintf(errmsg,"rtk server malloc error");
            return 0;
        }
        for (j=0;j<10;j++) svr->nmsg[i][j]=0;
        for (j=0;j<MAXOBSBUF;j++) svr->obs[i][j].n=0;
        strcpy(svr->cmds_periodic[i],!cmds_periodic[i]?"":cmds_periodic[i]);

        /* initialize receiver raw and rtcm control */
        init_raw(svr->raw+i,formats[i]);
        init_rtcm(svr->rtcm+i);

        /* set receiver and rtcm option */
        strcpy(svr->raw [i].opt,rcvopts[i]);
        strcpy(svr->rtcm[i].opt,rcvopts[i]);

        /* connect dgps corrections */
        svr->rtcm[i].dgps=svr->nav.dgps;
    }
    for (i=0;i<2;i++) { /* output peek buffer */
        if (!(svr->sbuf[i]=(uint8_t *)malloc(buffsize))) {
            tracet(1,"rtksvrstart: malloc error\n");
            sprintf(errmsg,"rtk server malloc error");
            return 0;
        }
    }
    /* set solution options */
    for (i=0;i<2;i++) {
        svr->solopt[i]=solopt[i];
    }
    /* set base station position */
    if (prcopt->refpos!=POSOPT_SINGLE) {
        for (i=0;i<6;i++) {
            svr->rtk.rb[i]=i<3?prcopt->rb[i]:0.0;
        }
    }
    /* update navigation data */
    for (i=0;i<MAXSAT*4 ;i++) svr->nav.eph [i].ttr=time0;
    for (i=0;i<MAXPRNGLO*2;i++) svr->nav.geph[i].tof=time0;
    for (i=0;i<NSATSBS*2;i++) svr->nav.seph[i].tof=time0;

    /* set monitor stream */
    svr->moni=moni;

    /* open input streams */
    for (i=0;i<8;i++) {
        rw=i<3?STR_MODE_R:STR_MODE_W;
        if (strs[i]!=STR_FILE) rw|=STR_MODE_W;
        if (!stropen(svr->stream+i,strs[i],rw,paths[i])) {
            sprintf(errmsg,"str%d open error path=%s",i+1,paths[i]);
            for (i--;i>=0;i--) strclose(svr->stream+i);
            return 0;
        }
        /* set initial time for rtcm and raw */
        if (i<3) {
            time=utc2gpst(timeget());
            svr->raw [i].time=strs[i]==STR_FILE?strgettime(svr->stream+i):time;
            svr->rtcm[i].time=strs[i]==STR_FILE?strgettime(svr->stream+i):time;
        }
    }
    /* sync input streams */
    strsync(svr->stream,svr->stream+1);
    strsync(svr->stream,svr->stream+2);

    /* write start commands to input streams */
    for (i=0;i<3;i++) {
        if (!cmds[i]) continue;
        strwrite(svr->stream+i,(unsigned char *)"",0); /* for connect */
        sleepms(100);
        strsendcmd(svr->stream+i,cmds[i]);
    }
    /* write solution header to solution streams */
    for (i=3;i<5;i++) {
        writesolhead(svr->stream+i,svr->solopt+(i-3), prcopt);
    }
    /* create rtk server thread */
#ifdef WIN32
    if (!(svr->thread=CreateThread(NULL,0,rtksvrthread,svr,0,NULL))) {
#else
    if (pthread_create(&svr->thread,NULL,rtksvrthread,svr)) {
#endif
        for (i=0;i<MAXSTRRTK;i++) strclose(svr->stream+i);
        sprintf(errmsg,"thread create error\n");
        return 0;
    }
    return 1;
}
/* stop rtk server -------------------------------------------------------------
* start rtk server thread
* args   : rtksvr_t *svr    IO rtk server
*          char    **cmds   I  input stream stop commands
*                              cmds[0]=input stream rover (NULL: no command)
*                              cmds[1]=input stream base  (NULL: no command)
*                              cmds[2]=input stream ephem (NULL: no command)
* return : none
*-----------------------------------------------------------------------------*/
extern void rtksvrstop(rtksvr_t *svr, const char **cmds)
{
    int i;

    tracet(3,"rtksvrstop:\n");

    /* write stop commands to input streams */
    rtksvrlock(svr);
    for (i=0;i<3;i++) {
        if (cmds[i]) strsendcmd(svr->stream+i,cmds[i]);
    }
    rtksvrunlock(svr);

    /* stop rtk server */
    svr->state=0;

    /* free rtk server thread */
#ifdef WIN32
    WaitForSingleObject(svr->thread,10000);
    CloseHandle(svr->thread);
#else
    pthread_join(svr->thread,NULL);
#endif
}
/* open output/log stream ------------------------------------------------------
* open output/log stream
* args   : rtksvr_t *svr    IO rtk server
*          int     index    I  output/log stream index
*                              (3:solution 1,4:solution 2,5:log rover,
*                               6:log base station,7:log correction)
*          int     str      I  output/log stream types (STR_???)
*          char    *path    I  output/log stream path
*          solopt_t *solopt I  solution options
* return : status (1:ok 0:error)
*-----------------------------------------------------------------------------*/
extern int rtksvropenstr(rtksvr_t *svr, int index, int str, const char *path,
                         const solopt_t *solopt, const prcopt_t *prcopt)
{
    tracet(3,"rtksvropenstr: index=%d str=%d path=%s\n",index,str,path);

    if (index<3||index>7||!svr->state) return 0;

    rtksvrlock(svr);

    if (svr->stream[index].state>0) {
        rtksvrunlock(svr);
        return 0;
    }
    if (!stropen(svr->stream+index,str,STR_MODE_W,path)) {
        tracet(2,"stream open error: index=%d\n",index);
        rtksvrunlock(svr);
        return 0;
    }
    if (index<=4) {
        svr->solopt[index-3]=*solopt;

        /* write solution header to solution stream */
        writesolhead(svr->stream+index,svr->solopt+(index-3),prcopt);
    }
    rtksvrunlock(svr);
    return 1;
}
/* close output/log stream -----------------------------------------------------
* close output/log stream
* args   : rtksvr_t *svr    IO rtk server
*          int     index    I  output/log stream index
*                              (3:solution 1,4:solution 2,5:log rover,
*                               6:log base station,7:log correction)
* return : none
*-----------------------------------------------------------------------------*/
extern void rtksvrclosestr(rtksvr_t *svr, int index)
{
    tracet(3,"rtksvrclosestr: index=%d\n",index);

    if (index<3||index>7||!svr->state) return;

    rtksvrlock(svr);

    strclose(svr->stream+index);

    rtksvrunlock(svr);
}
/* get observation data status -------------------------------------------------
* get current observation data status
* args   : rtksvr_t *svr    I  rtk server
*          int     rcv      I  receiver (0:rover,1:base,2:ephem)
*          gtime_t *time    O  time of observation data
*          int     *sat     O  satellite prn numbers
*          double  *az      O  satellite azimuth angles (rad)
*          double  *el      O  satellite elevation angles (rad)
*          int     **snr    O  satellite snr for each freq (dBHz)
*                              snr[i][j] = sat i freq j snr
*          int     *vsat    O  valid satellite flag
* return : number of satellites
*-----------------------------------------------------------------------------*/
extern int rtksvrostat(rtksvr_t *svr, int rcv, gtime_t *time, int *sat,
                       double *az, double *el, int **snr, int *vsat)
{
    int i,j,ns;

    tracet(4,"rtksvrostat: rcv=%d\n",rcv);

    if (!svr->state) return 0;
    rtksvrlock(svr);
    ns=svr->obs[rcv][0].n;
    if (ns>0) {
        *time=svr->obs[rcv][0].data[0].time;
    }
    for (i=0;i<ns;i++) {
        sat [i]=svr->obs[rcv][0].data[i].sat;
        az  [i]=svr->rtk.ssat[sat[i]-1].azel[0];
        el  [i]=svr->rtk.ssat[sat[i]-1].azel[1];
        for (j=0;j<NFREQ;j++) {
            snr[i][j]=(int)(svr->obs[rcv][0].data[i].SNR[j]);
        }
        if (svr->rtk.sol.stat==SOLQ_NONE||svr->rtk.sol.stat==SOLQ_SINGLE) {
            vsat[i]=svr->rtk.ssat[sat[i]-1].vs;
        }
        else {
            vsat[i]=svr->rtk.ssat[sat[i]-1].vsat[0];
        }
    }
    rtksvrunlock(svr);
    return ns;
}
/* get stream status -----------------------------------------------------------
* get current stream status
* args   : rtksvr_t *svr    I  rtk server
*          int     *sstat   O  status of streams
*          char    *msg     O  status messages
* return : none
*-----------------------------------------------------------------------------*/
extern void rtksvrsstat(rtksvr_t *svr, int *sstat, char *msg)
{
    int i;
    char s[MAXSTRMSG],*p=msg;

    tracet(4,"rtksvrsstat:\n");

    rtksvrlock(svr);
    for (i=0;i<MAXSTRRTK;i++) {
        sstat[i]=strstat(svr->stream+i,s);
        if (*s) p+=sprintf(p,"(%d) %s ",i+1,s);
    }
    rtksvrunlock(svr);
}
/* mark current position -------------------------------------------------------
* open output/log stream
* args   : rtksvr_t *svr    IO rtk server
*          char    *name    I  marker name
*          char    *comment I  comment string
* return : status (1:ok 0:error)
*-----------------------------------------------------------------------------*/
extern int rtksvrmark(rtksvr_t *svr, const char *name, const char *comment)
{
    char buff[MAXSOLMSG+1],tstr[40],*p,*q;
    double tow,pos[3];
    int i,sum,week;

    tracet(4,"rtksvrmark:name=%s comment=%s\n",name,comment);

    if (!svr->state) return 0;

    rtksvrlock(svr);

    time2str(svr->rtk.sol.time,tstr,3);
    tow=time2gpst(svr->rtk.sol.time,&week);
    ecef2pos(svr->rtk.sol.rr,pos);

    for (i=0;i<2;i++) {
        p=buff;
        if (svr->solopt[i].posf==SOLF_STAT) {
            p+=sprintf(p,"$MARK,%d,%.3f,%d,%.4f,%.4f,%.4f,%s,%s\r\n",week,tow,
                       svr->rtk.sol.stat,svr->rtk.sol.rr[0],svr->rtk.sol.rr[1],
                       svr->rtk.sol.rr[2],name,comment);
        }
        else if (svr->solopt[i].posf==SOLF_NMEA) {
            p+=sprintf(p,"$GPTXT,01,01,02,MARK:%s,%s,%.9f,%.9f,%.4f,%d,%s",
                       name,tstr,pos[0]*R2D,pos[1]*R2D,pos[2],svr->rtk.sol.stat,
                       comment);
            for (q=(char *)buff+1,sum=0;*q;q++) sum^=*q; /* check-sum */
            p+=sprintf(p,"*%02X\r\n",sum);
        }
        else {
            p+=sprintf(p,"%s MARK: %s,%s,%.9f,%.9f,%.4f,%d,%s\r\n",COMMENTH,
                       name,tstr,pos[0]*R2D,pos[1]*R2D,pos[2],svr->rtk.sol.stat,
                       comment);
        }
        strwrite(svr->stream+i+3,(uint8_t *)buff,(int)(p-buff));
        saveoutbuf(svr,(uint8_t *)buff,(int)(p-buff),i);
    }
    if (svr->moni) {
        p=buff;
        p+=sprintf(p,"%s MARK: %s,%s,%.9f,%.9f,%.4f,%d,%s\r\n",COMMENTH,
                   name,tstr,pos[0]*R2D,pos[1]*R2D,pos[2],svr->rtk.sol.stat,
                   comment);
        strwrite(svr->moni,(uint8_t *)buff,(int)(p-buff));
    }
    rtksvrunlock(svr);
    return 1;
}
