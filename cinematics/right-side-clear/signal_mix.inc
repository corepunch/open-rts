/* The recording uses this exact PCM byte sequence at all three occurrences. */
static int16_t cough[22050];
static size_t cough_length, cough_index;
static int cough_calls;
static bool cough_playing;

void CaptureCough(void) {
    if(!cough_length) {
        char path[1024];
        const char *speech=getenv("OPEN_RTS_SPEECH_DIR");
        if(!speech || snprintf(path,sizeof path,"%s/cough.pcm",speech)>=(int)sizeof path) exit(EXIT_FAILURE);
        FILE *file=fopen(path,"rb");
        if(!file) { fprintf(stderr,"Missing recorded cough: %s\n",path); exit(EXIT_FAILURE); }
        cough_length=fread(cough,sizeof *cough,sizeof cough/sizeof *cough,file);
        fclose(file);
        if(!cough_length || cough_length>AudioRate*4/5) {
            fprintf(stderr,"Cough has invalid length: %zu samples\n",cough_length);
            exit(EXIT_FAILURE);
        }
    }
    cough_index=0;
    cough_playing=true;
    ++cough_calls;
}

static void MixSignal(int16_t *stereo,int frames) {
    if(!cough_playing) return;
    for(int i=0;i<frames && cough_index<cough_length;++i) {
        for(int c=0;c<2;++c) {
            int value=cough[cough_index]+stereo[i*2+c]/2;
            stereo[i*2+c]=(int16_t)(value<-32768 ? -32768 : value>32767 ? 32767 : value);
        }
        ++cough_index;
    }
    if(cough_index==cough_length) cough_playing=false;
}

/* A quiet stereo tread pass marks the convoy continuing past the hiding patrol. */
static int tread;
void CaptureTread(void){tread=1;}
static void MixTread(int16_t *stereo,int frames){
    if(!tread)return;
    const int length=AudioRate*7;
    for(int i=0;i<frames;++i){
        if(tread>=length){tread=0;break;}
        double t=tread/(double)AudioRate;
        double envelope=sin(3.141592653589793*t/7.0);
        uint32_t n=(uint32_t)tread++*432766111u;
        n^=n>>17;
        double rattle=((double)(n&255u)/127.5-1.0)*0.12;
        double low=sin(6.283185307179586*56.0*t)*0.47+
                   sin(6.283185307179586*93.0*t)*0.29+rattle;
        double speed=0.70+0.30*sin(6.283185307179586*9.0*t);
        double pan=t/7.0;
        for(int c=0;c<2;++c){
            int sound=(int)(low*envelope*speed*2500*(c==0 ? pan : 1.0-pan));
            int mix=stereo[2*i+c]+sound;
            stereo[2*i+c]=(int16_t)(mix<-32768 ? -32768 : mix>32767 ? 32767 : mix);
        }
    }
}
