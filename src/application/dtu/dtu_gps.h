#ifndef __DTU_GPS_H__
#define __DTU_GPS_H__

#include <stdint.h>
#include <stdbool.h>

typedef struct {
	double latitude;
	double longitude;
	int satellites;
	int fix_quality; // 0=Invalid, 1=GPS, 2=DGPS
	double altitude;
	char time[12]; // HHMMSS.SS
	bool valid;
} dtu_gps_data_t;

extern dtu_gps_data_t g_gps_data;

#ifdef CONFIG_APP_DTU_GPS_ENABLE
void dtu_gps_init(void);
void dtu_gps_parse(const char *data, int len);
#else
static inline void dtu_gps_init(void)
{
}
static inline void dtu_gps_parse(const char *data, int len)
{
}
#endif

#endif
