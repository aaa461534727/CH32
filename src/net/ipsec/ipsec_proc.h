
#ifndef __IPSEC_PROC_H__
#define __IPSEC_PROC_H__

#include <stdint.h>
#include "lwip/ip.h"
#include "xy_system.h"

/*
#define IPSEC_IVSIZE    8
*/

/**
 * Debbugging for IKEv2 and IPsec
 */
#define IPSEC "IPsec: "
#define IPSEC_ERROR "IPsec error: "

/**
 * IPsec / IKEv2 debug configuration options are set here!
 */
// #define DEBUG 0

#if DEBUG
#include <stdio.h>
#define PRINTF(...) printf(__VA_ARGS__)
#define PRINT6ADDR(addr) PRINTF(" %02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x ", ((uint8_t *)addr)[0], ((uint8_t *)addr)[1], ((uint8_t *)addr)[2], ((uint8_t *)addr)[3], ((uint8_t *)addr)[4], ((uint8_t *)addr)[5], ((uint8_t *)addr)[6], ((uint8_t *)addr)[7], ((uint8_t *)addr)[8], ((uint8_t *)addr)[9], ((uint8_t *)addr)[10], ((uint8_t *)addr)[11], ((uint8_t *)addr)[12], ((uint8_t *)addr)[13], ((uint8_t *)addr)[14], ((uint8_t *)addr)[15])
#define PRINTLLADDR(lladdr) PRINTF(" %02x:%02x:%02x:%02x:%02x:%02x ", lladdr->addr[0], lladdr->addr[1], lladdr->addr[2], lladdr->addr[3], lladdr->addr[4], lladdr->addr[5])
#define IPSEC_MEM_STATS 1
#define IPSEC_TIME_STATS 1
#else
#define IPSEC_MEM_STATS 0
#define IPSEC_TIME_STATS 0
#define PRINTF(...)
#define PRINT6ADDR(addr)
#endif

/* End debug configuration options */

/**
 * The length (in bytes) of the ICV field in the ESP header and that of IKEv2's SK payload.
 *
 * The length of this field is in fact dependent upon the integrity transform, but as most IKEv2 / IPsec
 * transforms uses the below length I figure that it's safe to make it static.
 */
#define IPSEC_ICVLEN 12

#define PROTO_ESP 50
#define PROTO_AH 51

/* Maximum space overhead for each IPSec algo */
#define IPSEC_MAX_ESP_HLEN_4 94  /* 1(NEXT_HEADER) + 1(PAD_LEN) + 16(PADDING) + 32(ICV) + 20(NEW IP HEADER) + 8(ESP HEADER) + 16(IV) */
#define IPSEC_MAX_AH_HLEN_4 64   /* 12(AH HEADER) + 32(ICV) + 20(NEW IP HEADER) */
#define IPSEC_MAX_ESP_HLEN_6 114 /* 1(NEXT_HEADER) + 1(PAD_LEN) + 16(PADDING) + 32(ICV) + 40(NEW IP6 HEADER) + 8(ESP HEADER) + 16(IV) */
#define IPSEC_MAX_AH_HLEN_6 84   /* 12(AH HEADER) + 32(ICV) + 40(NEW IP6 HEADER) */
#define IPSEC_MAX_ESP_HLEN IPSEC_MAX_ESP_HLEN_6
#define IPSEC_MAX_AH_HLEN IPSEC_MAX_AH_HLEN_6
#define IPSEC_MAX_HLEN IPSEC_MAX_ESP_HLEN

#define IPSEC_TUNNEL (0)
#define IPSEC_TRANSPORT (1)

static inline void ipsec_assert(int condition)
{
  if (!condition)
  {
    xy_assert(0);
  }
}

typedef enum
{
  IPSEC_PROCESS_NONE,
  IPSEC_PROCESS_ERR,
  IPSEC_PROCESS_DONE
} ipsec_process_res_e;

/** return code convention:
 *
 *  return code < 0 indicates globally defines error messages
 *  return code == 0 indicates success
 *  return code > 0 is used as error count (i.e. "return 20;" means there are 20 errors)
 *
 */
typedef enum ipsec_status_list
{                                     /** This value is returned if ... */
  IPSEC_STATUS_SUCCESS = 0,           /**<  processing was successful */
  IPSEC_STATUS_NOT_IMPLEMENTED = -1,  /**<  the function is already there but the functionality is not yet implemented */
  IPSEC_STATUS_FAILURE = -2,          /**<  failure */
  IPSEC_STATUS_DATA_SIZE_ERROR = -3,  /**<  buffer is (unexpectedly) empty or haves wrong size */
  IPSEC_STATUS_NO_SPACE_IN_SPD = -4,  /**<  ipsec_spd_add() failed because there was no space left in SPD */
  IPSEC_STATUS_NO_POLICY_FOUND = -5,  /**<  no matching SPD policy was found */
  IPSEC_STATUS_NO_SA_FOUND = -6,      /**<  no matching SA was found */
  IPSEC_STATUS_BAD_PACKET = -7,       /**<  packet has a bad format or invalid fields */
  IPSEC_STATUS_BAD_PROTOCOL = -8,     /**<  SA has an unsupported protocol */
  IPSEC_STATUS_BAD_KEY = -9,          /**<  key is invalid or weak and was rejected */
  IPSEC_STATUS_TTL_EXPIRED = -10,     /**<  TTL value of a packet reached 0 */
  IPSEC_STATUS_NOT_INITIALIZED = -100 /**<  variables has never been initialized */
} ipsec_status;

typedef enum ipsec_ip_protocol_list
{                          /** IP protocol number for ... */
  IPSEC_PROTO_ICMP = 0x01, /**<  ICMP */
  IPSEC_PROTO_TCP = 0x06,  /**<  TCP  */
  IPSEC_PROTO_UDP = 0x11,  /**<  UDP  */
  IPSEC_PROTO_ESP = 0x32,  /**<  ESP  */
  IPSEC_PROTO_AH = 0x33    /**<  AH   */
} ipsec_ip_protocol;

struct pbuf *ipsec_output(struct pbuf *p);
struct pbuf *ipsec_input(struct pbuf *p);

#endif /* __IPSEC_PROC_H__ */