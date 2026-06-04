# src/crypto/Makefile - Cryptographic libraries


# Legacy crypto algorithms
obj-$(CONFIG_CRYPTO_BLAKE2S)         += src/crypto/legacy/blake2s.o
obj-$(CONFIG_CRYPTO_SHA1)            += src/crypto/legacy/sha1.o
obj-$(CONFIG_CRYPTO_BASE64)          += src/crypto/legacy/base64.o
obj-$(CONFIG_CRYPTO_MD5)             += src/crypto/legacy/md5.o
obj-$(CONFIG_CRYPTO_SHA256)          += src/crypto/legacy/sha256.o
obj-$(CONFIG_CRYPTO_SM3)             += src/crypto/legacy/sm3.o
obj-$(CONFIG_CRYPTO_SM2)             += src/crypto/legacy/sm2.o
obj-$(CONFIG_CRYPTO_CHACHA20)        += src/crypto/legacy/chacha20.o
obj-$(CONFIG_CRYPTO_POLY1305)        += src/crypto/legacy/poly1305-donna.o
obj-$(CONFIG_CRYPTO_CHACHA20POLY1305) += src/crypto/legacy/chacha20poly1305.o
obj-$(CONFIG_CRYPTO_X25519)          += src/crypto/legacy/x25519.o

# Includes
INCLUDES += -Isrc/crypto -Isrc/crypto/legacy -Isrc/application/wireguard/crypto

# MbedTLS mini profile (HTTPS TLS/SSL required subset)
MBEDTLS_MINI_BASE_OBJS := src/crypto/mbedtls/library/aes.o \
                          src/crypto/mbedtls/library/asn1parse.o \
                          src/crypto/mbedtls/library/asn1write.o \
                          src/crypto/mbedtls/library/bignum.o \
                          src/crypto/mbedtls/library/bignum_core.o \
                          src/crypto/mbedtls/library/bignum_mod.o \
                          src/crypto/mbedtls/library/bignum_mod_raw.o \
                          src/crypto/mbedtls/library/cipher.o \
                          src/crypto/mbedtls/library/cipher_wrap.o \
                          src/crypto/mbedtls/library/constant_time.o \
                          src/crypto/mbedtls/library/ctr_drbg.o \
                          src/crypto/mbedtls/library/ecdh.o \
                          src/crypto/mbedtls/library/ecp.o \
                          src/crypto/mbedtls/library/ecp_curves.o \
                          src/crypto/mbedtls/library/entropy.o \
                          src/crypto/mbedtls/library/entropy_poll.o \
                          src/crypto/mbedtls/library/error.o \
                          src/crypto/mbedtls/library/gcm.o \
                          src/crypto/mbedtls/library/hmac_drbg.o \
                          src/crypto/mbedtls/library/md.o \
                          src/crypto/mbedtls/library/oid.o \
                          src/crypto/mbedtls/library/pk.o \
                          src/crypto/mbedtls/library/pk_wrap.o \
                          src/crypto/mbedtls/library/pkparse.o \
                          src/crypto/mbedtls/library/platform.o \
                          src/crypto/mbedtls/library/platform_util.o \
                          src/crypto/mbedtls/library/rsa.o \
                          src/crypto/mbedtls/library/rsa_alt_helpers.o \
                          src/crypto/mbedtls/library/sha256.o \
                          src/crypto/mbedtls/library/ssl_client.o \
                          src/crypto/mbedtls/library/ssl_ciphersuites.o \
                          src/crypto/mbedtls/library/ssl_msg.o \
                          src/crypto/mbedtls/library/ssl_tls.o \
                          src/crypto/mbedtls/library/ssl_tls12_client.o \
                          src/crypto/mbedtls/library/x509.o \
                          src/crypto/mbedtls/library/x509_crt.o \
                          src/crypto/mbedtls_port.o

MBEDTLS_MINI_COMPAT_EXTRA_OBJS := src/crypto/mbedtls/library/ecdsa.o \
                                   src/crypto/mbedtls/library/pk_ecc.o \
                                   src/crypto/mbedtls/library/poly1305.o \
                                   src/crypto/mbedtls/library/chacha20.o \
                                   src/crypto/mbedtls/library/chachapoly.o

MBEDTLS_MINI_COMPAT_OBJS := $(MBEDTLS_MINI_BASE_OBJS) \
                            $(MBEDTLS_MINI_COMPAT_EXTRA_OBJS)

MBEDTLS_MINI_ULTRA_OBJS := $(MBEDTLS_MINI_BASE_OBJS) \
                           src/crypto/mbedtls/library/pk_ecc.o

MBEDTLS_FULL_OBJS := $(patsubst %.c,%.o,$(wildcard src/crypto/mbedtls/library/*.c)) \
                     src/crypto/mbedtls_port.o

# Fallback to MINI-COMPAT when profile symbol is absent in legacy .config
ifeq ($(CONFIG_MBEDTLS),y)
  ifeq ($(CONFIG_MBEDTLS_BUILD_FULL),y)
obj-y += $(MBEDTLS_FULL_OBJS)
  else
    ifeq ($(CONFIG_MBEDTLS_MINI_ULTRA),y)
obj-y += $(MBEDTLS_MINI_ULTRA_OBJS)
    else
obj-y += $(MBEDTLS_MINI_COMPAT_OBJS)
    endif
  endif
endif

INCLUDES += -Isrc/crypto/mbedtls/include
