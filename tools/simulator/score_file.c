// SPDX-License-Identifier: Apache-2.0
#include "score_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

bool score_file_demo(void)
{
    const char *demo=getenv("SNAP_DEFUSE_DEMO");
    return demo && *demo;
}

void score_file_restore(pair_t *p)
{
    const char *path=getenv(score_file_demo()?"SNAP_DEFUSE_DEMO":"SNAP_DEFUSE_SAVE");
    if (!path || !*path) return;
    FILE *file=fopen(path,"rb");
    if (!file) return;
    /* Original files contain A and B only. The spare device starts empty. */
    sd_save_t blob;
    for (unsigned i=0;i<SIM_UNITS;i++) {
        size_t n=fread(&blob,1,sizeof blob,file);
        if (!n && feof(file) && i==2) break;
        if (n!=sizeof blob || !sd_decode(&p->player[i].book.profile,&blob))
            fprintf(stderr,"Ignoring invalid local score file for device %u\n",i);
    }
    /* Optional preferences follow the unchanged v1 score records. */
    for (unsigned i=0;i<SIM_UNITS;i++) {
        int option=fgetc(file);
        if (option>=0 && option<=SD_OPTIONS) p->settings[i]=(uint8_t)option;
    }
    for (unsigned i=0;i<2;i++) p->peer[i].game.state.options=p->settings[p->unit[i]];
    fclose(file);
}

void score_file_save(const pair_t *p)
{
    if (score_file_demo()) return; /* Never write from the example session. */
    const char *path=getenv("SNAP_DEFUSE_SAVE");
    if (!path || !*path) return;
    char *tmp=malloc(strlen(path)+5);
    if (!tmp) return;
    strcpy(tmp,path);
    strcat(tmp,".tmp");
    FILE *file=fopen(tmp,"wb");
    bool ok=file!=NULL;
    if (file) {
        for (unsigned i=0;i<SIM_UNITS;i++) {
            sd_save_t blob;
            sd_encode(&p->player[i].book.profile,&blob);
            if (fwrite(&blob,sizeof blob,1,file)!=1) ok=false;
        }
        if ((p->settings[0] || p->settings[1] || p->settings[2]) &&
            fwrite(p->settings,1,SIM_UNITS,file)!=SIM_UNITS) ok=false;
        if (fclose(file)) ok=false;
#ifdef _WIN32
        if (ok) ok=MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
        if (ok) ok=rename(tmp,path)==0;
#endif
        if (!ok) remove(tmp);
    }
    if (!ok) fprintf(stderr,"Failed to save local scores\n");
    free(tmp);
}
