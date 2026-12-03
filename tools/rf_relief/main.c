/* Cast a terrain cell south to north in Rustfront's 48 x 32 projection.
 * Output three RGBA pieces followed by a byte mask of visible high ground. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>

static int height, seed;
static double width, jag;

static double smooth(double x) {
    x = fmax(0, fmin(1, x));
    return x*x*(3-2*x);
}

static double mix(double a, double b, double t) { return a+(b-a)*t; }

/* 48 pixels per ground cell at an elevation whose sine is 32/48. A rise
 * of one cell therefore projects to 48*cos(elevation) pixels vertically. */
static double projected_cell_rise(void) { return sqrt(48.*48 - 32.*32); }

static double ramp_depth(double along) {
    /* Ease into the two flats with a linear grade through the middle.
     * The integral of that grade over one cell is (1 - ease) times its peak. */
    double ease = fmin(.10, 1 - height / projected_cell_rise());
    if (along <= 0 || along >= 1 || ease <= 0) return fmax(0, fmin(1, along));
    double depth = along < ease ? along*along / (2*ease) :
                   along > 1-ease ? 1-ease - (1-along)*(1-along) / (2*ease) :
                   along - ease/2;
    return depth / (1-ease);
}

static double hash(int x, int y, int n, int salt) {
    uint32_t h = ((x+n)%n)*73856093u ^ ((y+n)%n)*19349663u ^ (seed+salt)*83492791u;
    h = (h ^ (h>>16))*0x45d9f3bu;
    h = (h ^ (h>>16))*0x45d9f3bu;
    return (h ^ (h>>16))/(double)UINT32_MAX - .5;
}

/* Periodic, piecewise planar noise gives broken facets instead of fluting. */
static double noise(double u, double v, int n, int salt) {
    int x = floor(u*n), y = floor(v*n);
    double a = u*n-x, b = v*n-y;
    double p = hash(x,y,n,salt), q = hash(x+1,y+1,n,salt);
    return a>b ? p*(1-a)+q*b+hash(x+1,y,n,salt)*(a-b)
               : p*(1-b)+q*a+hash(x,y+1,n,salt)*(b-a);
}

typedef struct { double d, flank, grain, band; } sample_t;
static sample_t field[50][257];

static sample_t surface(int mask, int variant, int sides, double u, double v) {
    double f = mix(mix(!!(mask&8),mask&1,u),mix(!!(mask&4),!!(mask&2),u),v);
    double window = smooth(4*fmin(u,1-u))*smooth(4*fmin(v,1-v));
    double block = mix(noise(u,v,4,2),noise(u,v,4,3+variant),window);
    double chip = noise(u,v,13,9);
    double t = .5 + (.5-f-jag*(.56*block+.14*chip))/width;
    double d = smooth(t);
    /* Folded bedding planes interrupt the slope. Displacement goes to zero
     * at both ends so even a back-facing lip stays below the plateau. */
    double band = d*2.35 + 1.2*block + .30*chip;
    double grain = noise(u+.18*d,v+.55*d,9,12);
    d += d*(1-d)*(.19*sin(6.283185*band)+.38*grain);
    double flank = 1;
    if (sides >= 0) {
        double across = mask==9 || mask==6 ? u : v;
        flank = fmax(sides&1 ? 1-smooth(across/.16) : 0,
                     sides&2 ? 1-smooth((1-across)/.16) : 0);
        d = mix(ramp_depth(1-f),d,flank);
    }
    assert(d >= 0 && d <= 1);
    return (sample_t){height*d,flank,grain,band};
}

static void cast(int mask, int variant, int sides) {
    uint8_t image[96][48][4]={0}, top[32][48]={0};
    for (int i=0;i<50;i++)
        for (int j=0;j<=256;j++)
            field[i][j]=surface(mask,variant,sides,(i-.5)/48,j/256.);
    for (int x=0;x<48;x++) {
        int i=x+1, end=ceil(32+field[i][256].d-.5);
        for (int j=255;j>=0;j--) {
            sample_t s=field[i][j];
            int row=ceil(j/8.+s.d-.5);
            if (row>=end) continue;
            double a=(field[i+1][j].d-field[i-1][j].d)*24;
            double b=(field[i][j+1].d-s.d)*256;
            double slope=hypot(a,b), vertical=projected_cell_rise();
            double light=fmax(0,(-.45*a+.72*vertical+.52*b)/hypot(vertical,slope));
            int track=s.flank<.5 && slope<=vertical+1e-8;
            for (int y=row;y<end;y++) {
                if (s.d<.6 && slope<25) {
                    if (y<32) top[y][x]=255;
                    continue;
                }
                if (s.d>height-.6 && slope<25) continue;
                double seam=1-smooth(fabs(s.band-round(s.band))/.13);
                double k=track ? .80+.30*light+.26*s.grain :
                    .60+.55*light+.38*s.grain-.08*seam
                    -.21*smooth((s.d/height-.78)/.22);
                k += .10*hash(x,y,96,variant);
                uint8_t *p=image[y][x];
                p[0]=k*(track?128:153);
                p[1]=k*(track?108:123);
                p[2]=k*(track?80:96);
                p[3]=255;
            }
            end=row;
        }
    }
    fwrite(image,sizeof image,1,stdout);
    fwrite(top,sizeof top,1,stdout);
}

int main(int argc, char **argv) {
    if (argc!=6) return 1;
    height=atoi(argv[1]);
    int variants=atoi(argv[2]);
    width=atof(argv[3]);
    jag=atof(argv[4]);
    seed=atoi(argv[5]);
    if (height<1 || height>projected_cell_rise() || variants<1 || width<=0) {
        fputs("rf_relief: one-cell ramps must fit within a 45-degree grade\n", stderr);
        return 1;
    }
    for (int m=1;m<15;m++)
        for (int v=0;v<variants;v++) cast(m,v,-1);
    int ramps[]={9,3,6,12};
    for (int d=0;d<4;d++)
        for (int s=0;s<4;s++) cast(ramps[d],0,s);
    return fflush(stdout) || ferror(stdout);
}
