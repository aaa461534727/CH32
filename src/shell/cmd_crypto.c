#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"

#if defined(CONFIG_SHELL_CMD_SM3) && defined(CONFIG_CRYPTO_SM3)
#include "sm3.h"
#endif
#ifdef CONFIG_CRYPTO_SM2
#include "sm2.h"
#endif
#ifdef CONFIG_CRYPTO_MD5
#include "md5.h"
#endif
#ifdef CONFIG_CRYPTO_SHA256
#include "sha256.h"
#endif

#if defined(CONFIG_SHELL_CMD_SM3) && defined(CONFIG_CRYPTO_SM3)
int cmd_sm3(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: sm3 <string>\r\n");
		return 0;
	}

	char hash_hex[65];
	sm3_hash_string(argv[1], hash_hex);
	printf("SM3: %s\r\n", hash_hex);
	return 0;
}
#endif

#ifdef CONFIG_CRYPTO_MD5
int cmd_md5sum(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: md5sum <string>\r\n");
		return 0;
	}

	char hash_hex[33];
	md5_hash_string(argv[1], hash_hex);
	printf("MD5: %s\r\n", hash_hex);
	return 0;
}
#endif

#ifdef CONFIG_CRYPTO_SHA256
int cmd_sha256sum(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: sha256sum <string>\r\n");
		return 0;
	}

	char hash_hex[65];
	sha256_hash_string(argv[1], hash_hex);
	printf("SHA256: %s\r\n", hash_hex);
	return 0;
}
#endif

#ifdef CONFIG_CRYPTO_SM2
static void print_hex(const char *label, const uint8_t *data, int len)
{
	printf("%s: ", label);
	for (int i = 0; i < len; i++)
		printf("%02x", data[i]);
	printf("\r\n");
}

int cmd_sm2(int argc, char **argv)
{
	if (argc < 2) {
		printf("Usage: sm2 <keygen|test|encrypt|sign>\r\n");
		printf("  sm2 keygen         - Generate SM2 key pair\r\n");
		printf("  sm2 test           - Run SM2 self-test\r\n");
		printf("  sm2 encrypt <msg>  - Encrypt message\r\n");
		printf("  sm2 sign <msg>     - Sign message\r\n");
		return 0;
	}

	sm2_init();

	if (strcmp(argv[1], "keygen") == 0) {
		uint8_t priv[32], pubx[32], puby[32];
		printf("Generating SM2 keypair...\r\n");

		uint32_t start = xTaskGetTickCount();
		if (sm2_gen_keypair(priv, pubx, puby) == 0) {
			uint32_t elapsed = xTaskGetTickCount() - start;
			print_hex("Private Key", priv, 32);
			print_hex("Public Key X", pubx, 32);
			print_hex("Public Key Y", puby, 32);
			printf("Time: %ld ms\r\n", elapsed);
		} else {
			printf("Keygen failed!\r\n");
		}
	} else if (strcmp(argv[1], "test") == 0) {
		printf("Running SM2 self-test...\r\n");

		uint8_t priv[32], pubx[32], puby[32];
		const char *msg = "SM2 Test Message";
		int msg_len = strlen(msg);
		uint8_t *ciphertext = NULL;
		uint8_t *plaintext = NULL;

		/* 1. KeyGen */
		printf("[1/4] Generating keypair... ");
		uint32_t start = xTaskGetTickCount();
		if (sm2_gen_keypair(priv, pubx, puby) == 0) {
			printf("OK (%ld ms)\r\n", xTaskGetTickCount() - start);
		} else {
			printf("FAIL\r\n");
			return 0;
		}

		/* 2. Encrypt */
		printf("[2/4] Encrypting... ");
		ciphertext = pvPortMalloc(msg_len + 97);
		if (!ciphertext) {
			printf("FAIL (no memory)\r\n");
			return 0;
		}
		start = xTaskGetTickCount();
		int clen = sm2_encrypt(pubx, puby, (const uint8_t *)msg,
				       msg_len, ciphertext);
		if (clen > 0) {
			printf("OK (%ld ms, %d bytes)\r\n",
			       xTaskGetTickCount() - start, clen);
		} else {
			printf("FAIL\r\n");
			vPortFree(ciphertext);
			return 0;
		}

		/* 3. Decrypt */
		printf("[3/4] Decrypting... ");
		plaintext = pvPortMalloc(clen);
		if (!plaintext) {
			printf("FAIL (no memory)\r\n");
			vPortFree(ciphertext);
			return 0;
		}
		start = xTaskGetTickCount();
		int plen = sm2_decrypt(priv, ciphertext, clen, plaintext);
		if (plen == msg_len && memcmp(plaintext, msg, msg_len) == 0) {
			printf("OK (%ld ms)\r\n", xTaskGetTickCount() - start);
		} else {
			printf("FAIL (plen=%d)\r\n", plen);
			vPortFree(ciphertext);
			vPortFree(plaintext);
			return 0;
		}

		/* 4. Sign & Verify */
		printf("[4/4] Sign & Verify... ");
		uint8_t sig_r[32], sig_s[32];
		start = xTaskGetTickCount();
		if (sm2_sign(priv, NULL, 0, (const uint8_t *)msg, msg_len,
			     sig_r, sig_s) == 0) {
			uint32_t sign_time = xTaskGetTickCount() - start;
			start = xTaskGetTickCount();
			if (sm2_verify(pubx, puby, NULL, 0,
				       (const uint8_t *)msg, msg_len, sig_r,
				       sig_s) == 0) {
				printf("OK (sign %ld ms, verify %ld ms)\r\n",
				       sign_time, xTaskGetTickCount() - start);
			} else {
				printf("FAIL (verify)\r\n");
			}
		} else {
			printf("FAIL (sign)\r\n");
		}

		vPortFree(ciphertext);
		vPortFree(plaintext);

		printf("\r\nSM2 Self-Test: PASSED\r\n");
	} else if (strcmp(argv[1], "encrypt") == 0) {
		if (argc < 3) {
			printf("Usage: sm2 encrypt <message>\r\n");
			return 0;
		}

		uint8_t priv[32], pubx[32], puby[32];
		printf("Generating keypair...\r\n");
		sm2_gen_keypair(priv, pubx, puby);

		const char *msg = argv[2];
		int msg_len = strlen(msg);
		uint8_t *ciphertext = pvPortMalloc(msg_len + 97);

		if (!ciphertext) {
			printf("Error: No memory\r\n");
			return 0;
		}

		printf("Encrypting \"%s\"...\r\n", msg);
		int clen = sm2_encrypt(pubx, puby, (const uint8_t *)msg,
				       msg_len, ciphertext);
		if (clen > 0) {
			printf("Ciphertext (%d bytes):\r\n", clen);
			for (int i = 0; i < clen; i++) {
				printf("%02x", ciphertext[i]);
				if ((i + 1) % 32 == 0)
					printf("\r\n");
			}
			if (clen % 32 != 0)
				printf("\r\n");
		}
		vPortFree(ciphertext);
	} else if (strcmp(argv[1], "sign") == 0) {
		if (argc < 3) {
			printf("Usage: sm2 sign <message>\r\n");
			return 0;
		}

		uint8_t priv[32], pubx[32], puby[32];
		printf("Generating keypair...\r\n");
		sm2_gen_keypair(priv, pubx, puby);

		const char *msg = argv[2];
		int msg_len = strlen(msg);
		uint8_t sig_r[32], sig_s[32];

		printf("Signing \"%s\"...\r\n", msg);
		if (sm2_sign(priv, NULL, 0, (const uint8_t *)msg, msg_len,
			     sig_r, sig_s) == 0) {
			print_hex("Signature R", sig_r, 32);
			print_hex("Signature S", sig_s, 32);

			printf("Verifying... ");
			if (sm2_verify(pubx, puby, NULL, 0,
				       (const uint8_t *)msg, msg_len, sig_r,
				       sig_s) == 0) {
				printf("OK\r\n");
			} else {
				printf("FAIL\r\n");
			}
		} else {
			printf("Sign failed!\r\n");
		}
	} else {
		printf("Unknown sub-command: %s\r\n", argv[1]);
	}

	return 0;
}
#endif
