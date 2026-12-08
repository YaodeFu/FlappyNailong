#ifndef RECORD_H
#define RECORD_H

#include "fb.h"

int  record_load_all(const char *filename, SaveData *out);
void record_save_all(const char *filename, const SaveData *in);
int  record_load(const char *filename, int *best, int *best_stage, int *skin);
void record_save(const char *filename, int best, int best_stage, int skin);

#endif /* RECORD_H */
