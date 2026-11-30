#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RATE = 22050 };

static uint32_t le32(const unsigned char *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static double noise(void)
{
    static uint32_t x = 60731;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return 2.0 * (x & 65535) / 65535.0 - 1.0;
}

static int cough(FILE *out)
{
    double low = 0, high = 0;
    for (int i = 0; i < RATE * 46 / 100; ++i) {
        double t = (double)i / RATE;
        double burst = 0;
        const double marks[] = {0.044, 0.208};
        for (int j = 0; j < 2; ++j) {
            double q = t - marks[j];
            if (q > 0) burst += (j ? .68 : 1) * (1.0 - exp(-145*q)) * exp(-18*q);
        }
        double r = noise();
        low += .11 * (r-low);
        high += .28 * (r-high);
        double phase = 6.2831853 * (132*t-36*t*t);
        double rasp = (high-low)*0.96 + 0.10*sin(phase) + 0.065*sin(5*phase);
        int16_t s = (int16_t)lrint(30000 * burst * rasp);
        if (fwrite(&s,sizeof s,1,out)!=1) return 1;
    }
    return 0;
}

int main(int argc,char **argv)
{
    if (argc < 3) return 1;
    FILE *out = fopen(argv[2],"wb");
    if (!out) return 2;
    if (!strcmp(argv[1],"--cough")) return cough(out) || fclose(out);
    FILE *in = fopen(argv[1],"rb");
    if (!in) return 3;
    unsigned char h[12];
    if (fread(h,1,12,in)!=12 || memcmp(h,"RIFF",4) || memcmp(h+8,"WAVE",4)) return 4;
    size_t count = 0;
    while (fread(h,1,8,in)==8) {
        uint32_t size = le32(h+4);
        if (!memcmp(h,"data",4)) { count=size/2; break; }
        if (fseek(in,size+(size&1),SEEK_CUR)) return 5;
    }
    if (count < RATE/10 || count > RATE*20) return 6;
    int16_t *pcm=malloc(count*sizeof(*pcm));
    if(!pcm || fread(pcm,sizeof(*pcm),count,in)!=count)return 7;
    fclose(in);
    int radio=argc>3 && !strcmp(argv[3],"radio");
    double sum=0, max=0, bass=0, air=0;
    for(size_t i=0;i<count;++i) {
        double x=pcm[i];
        if(radio) {
            bass += .075*(x-bass);
            air += .51*(x-bass-air);
            x=air;
        }
        pcm[i]=(int16_t)fmax(-32768,fmin(32767,lrint(x)));
        sum+=x*x;
        if(fabs(x)>max)max=fabs(x);
    }
    if(max<500)return 8;
    double gain=fmin(4600/sqrt(sum/count),25500/max);
    for(size_t i=0;i<count;++i) {
        double window=fmin(1.,fmin((double)i/65,(double)(count-i)/120));
        pcm[i]=(int16_t)lrint(pcm[i]*gain*window);
    }
    if(fwrite(pcm,sizeof(*pcm),count,out)!=count)return 9;
    free(pcm);
    return fclose(out);
}
