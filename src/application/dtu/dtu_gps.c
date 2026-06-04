#include "dtu_gps.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

dtu_gps_data_t g_gps_data;

static char line_buf[128];
static int line_idx = 0;

void dtu_gps_init(void)
{
	memset(&g_gps_data, 0, sizeof(g_gps_data));
	line_idx = 0;
}

static void parse_nmea_line(char *line)
{
	// Simple parser for $GPGGA
	// $GPGGA,HHMMSS.SS,LAT,N,LON,E,FS,NOS,HDOP,ALT,M,HEIGHT,M,,*CS
	if (strncmp(line, "$GPGGA", 6) == 0) {
		char *token;
		int field = 0;
		char *rest = line;

		// Reset valid flag while parsing
		// g_gps_data.valid = false;

		while ((token = strsep(&rest, ",")) != NULL) {
			switch (field) {
			case 1: // Time
				strncpy(g_gps_data.time, token, 11);
				break;
			case 2: // Latitude
				if (strlen(token) > 0) {
					double val = atof(token);
					int deg = (int)(val / 100);
					g_gps_data.latitude =
						deg + (val - deg * 100) / 60.0;
				}
				break;
			case 3: // N/S
				if (token[0] == 'S')
					g_gps_data.latitude =
						-g_gps_data.latitude;
				break;
			case 4: // Longitude
				if (strlen(token) > 0) {
					double val = atof(token);
					int deg = (int)(val / 100);
					g_gps_data.longitude =
						deg + (val - deg * 100) / 60.0;
				}
				break;
			case 5: // E/W
				if (token[0] == 'W')
					g_gps_data.longitude =
						-g_gps_data.longitude;
				break;
			case 6: // Fix Quality
				g_gps_data.fix_quality = atoi(token);
				break;
			case 7: // Satellites
				g_gps_data.satellites = atoi(token);
				break;
			case 9: // Altitude
				g_gps_data.altitude = atof(token);
				break;
			}
			field++;
		}

		if (g_gps_data.fix_quality > 0) {
			g_gps_data.valid = true;
		} else {
			g_gps_data.valid = false;
		}
	}
}

void dtu_gps_parse(const char *data, int len)
{
	for (int i = 0; i < len; i++) {
		char c = data[i];
		if (c == '\r' || c == '\n') {
			if (line_idx > 0) {
				line_buf[line_idx] = 0;
				parse_nmea_line(line_buf);
				line_idx = 0;
			}
		} else if (c == '$') {
			// Start of new line potentially, reset
			line_idx = 0;
			line_buf[line_idx++] = c;
		} else {
			if (line_idx < (int)sizeof(line_buf) - 1) {
				line_buf[line_idx++] = c;
			} else {
				// Buffer overflow, reset
				line_idx = 0;
			}
		}
	}
}
