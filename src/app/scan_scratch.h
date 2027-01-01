#ifndef APP_SCAN_SCRATCH_H
#define APP_SCAN_SCRATCH_H

#include "bands.h"

#define SCAN_FLOOR_BUCKETS 16u
#define HF_SCRATCH_BANDS 11u
#define HF_SCRATCH_BUCKETS 16u
#define HF_SCRATCH_MARKS 96u

typedef struct {
  uint32_t f;
  uint16_t rssi;
  uint8_t snr;
} HfMark;

/* Normal and HF scans are mutually exclusive and initialize their state
 * before use, so their temporary floor tables and result marks can overlap. */
typedef union {
  struct {
    uint16_t floor_rssi[2][SCAN_FLOOR_BUCKETS];
    uint8_t warm[2][SCAN_FLOOR_BUCKETS];
    uint8_t age[2][SCAN_FLOOR_BUCKETS];
  } scan;
  struct {
    uint16_t floor[HF_SCRATCH_BANDS][HF_SCRATCH_BUCKETS];
    uint8_t snr_floor[HF_SCRATCH_BANDS][HF_SCRATCH_BUCKETS];
    uint8_t warm[HF_SCRATCH_BANDS][HF_SCRATCH_BUCKETS];
    HfMark marks[HF_SCRATCH_MARKS];
  } hf;
} ScanScratch;

extern ScanScratch gScanScratch;

#endif
