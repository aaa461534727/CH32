#ifndef __ESP_H__
#define __ESP_H__

#include "lwip/ip.h"
#include "lwip/prot/ip6.h"
#include "sad.h"

#define IPSEC_MTU (1400)
#define IPSEC_ESP_IV_SIZE (16)										 /**< Defines the size (in bytes) of the Initialization Vector used by DES and 3DES */
#define IPSEC_ESP_SPI_SIZE (4)										 /**< Defines the size (in bytes) of the SPI of an ESP packet */
#define IPSEC_ESP_SEQ_SIZE (4)										 /**< Defines the size (in bytes) of the Sequence Number of an ESP packet */
#define IPSEC_ESP_HDR_SIZE (IPSEC_ESP_SPI_SIZE + IPSEC_ESP_SEQ_SIZE) /**< Defines the size (in bytes) of the ESP header. Actually it defines just the size of the header which is located in */

struct esp_header
{
	uint32_t spi;
	uint32_t seqno;
	/**
	  * IV and the data will now follow. These are both of variable length.

	unsigned char     iv[IPSEC_IVSIZE];
	unsigned char     data[0];
	*/
};

// #pragma pack(pop)

ipsec_status ipsec_esp_decapsulate_4(struct ip_hdr *packet, int *len);
ipsec_status ipsec_esp_encapsulate_4(struct ip_hdr *packet, int *len, sad_entry_t *sa);
ipsec_status ipsec_esp_decapsulate_6(struct ip6_hdr *packet, int *len);
ipsec_status ipsec_esp_encapsulate_6(struct ip6_hdr *packet, int *len, sad_entry_t *sa);

#endif /* __ESP_H__ */
