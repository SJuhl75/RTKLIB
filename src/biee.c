/* Best integer equivariant estimator (BIEE) function */

#include "rtklib.h"

#define MAXHIST     240     /* max number of history data */
#define MAXN        32      /* max number of satellites */
#define MAXEPOCH    600     /* max number of epoches */

/* typedef struct {            /* observation data */
/*    gtime_t time;           /* time */
/*    double obs[MAXN][3];    /* observation */
/*    float  snr [MAXN];      /* signal strength */
/*    int    fix [MAXN];      /* ambiguity fix flag (1:fix,2:hold) */
/*    int    exc [MAXN];      /* exclude flag (1:excluded) */
/* } obsd_t;*/

/* Best integer equivariant estimator (BIEE) function ---------------------------
* args   : double *x       I  initial state vector (n)
*          double *P       I  initial covariance matrix (n x n)
*          obsd_t *obs    I  observation data for an epoch
*          int n           I  number of state components (4 or 6)
*          double *dt      I  time interval since previous epoch (s)
*          double *ion     I  ionospheric parameters {a0,a1,a2,a3} (s)
*          double *refpos  I  receiver reference position for relativity correction (m)
*          int ns          I  number of satellites
*          nav_t *nav      I  navigation messages
*          sol_t *sol      I  solution for doppler residuals (NULL: no correction)
*          double *vel     O  output velocity (m/s)
*          double *xa      O  output updated state vector (n)
*          double *Pa      O  output updated covariance matrix (n x n)
*          char  *msg      O  status message
* return : 1 (ok) or 0 (fail)
*-----------------------------------------------------------------------------*/
extern int biee(const double *x, const double *P, const obsd_t *obs, const int n,
                const double *dt, const double *ion, const double *refpos,
                const int ns, const nav_t *nav, const sol_t *sol, double *vel,
                double *xa, double *Pa, char *msg)
{
    double xp[MAXSTA], Pp[MAXSTA*MAXSTA], *H, *R;
    double v[n], pos[3], rr[3], posp[3], dts[2], e[3], P0=1E-6, sig[3], *D;
    double alpha=0.5,beta=1E-4,ld=10.0,NE=4.0,PHI=0.4,ave=0.01;
    double var[NSYS]={1,2,5,7,8,6,9};
    /* VAR_POSGPS,VAR_POSGLO,VAR_POSGAL,VAR_POSBDS,VAR_POSQZS}; /* NUMSYS -> NSYS */
    int i,j,k=0,info=0,*ix,na=n+2;
    char str[128]="";
    
    /* check input parameters */
    if (n!=4&&n!=6) {
        strcpy(msg,"invalid number of states");
        return 0;
    }
    if (ns<4) {
        strcpy(msg,"lack of satellites");
        return 0;
    }
    H=mat(na,ns); R=mat(ns,ns); ix=imat(ns,1); D=mat(n,1);
    
    for (i=0;i<ns;i++) ix[i]=i;
    for (i=0;i<n;i++) D[i]=1.0;
    
    for (i=0;i<ns;i++) {
        /* pseudorange measurement error */
        sig[0]=sqrt(var[satsys(obs[i].sat,NULL)]);
        /* carrier-phase measurement error */
        sig[1]=PHI*sig[0]/sin(obs[i].el); /* The el member in the obsd_t structure refers to the elevation angle of the satellite. It seems that this member is not defined in the version of RTKLIB that you are using, or it has a different name. */
        /* doppler measurement error */
        sig[2]=fabs(obs[i].dop)*ave;		/* dop -> D[] */
        for (j=0;j<3;j++) R[i+j*ns]=sig[j]*sig[j];
    }
    for (i=0;i<n;i++) {
        for (j=0;j<n;j++) {
            Pk[i+j*nx]=Pp[i+j*nx]-K[i]*H[j];
        }
    }
    tracep=trace(nx,Pp);
    tracek=trace(nx,Pk);
    if (tracek>0.0&&tracep>0.0) fact=sqrt(tracep/tracek); else fact=1.0;
    for (i=0;i<nx;i++) {
        xp[i]=xk[i]+fact*K[i];
        for (j=0;j<nx;j++) {
            Pp[i+j*nx]=fact*Pk[i+j*nx];
        }
    }
    free(H);
    free(R);
    return 1;
}
