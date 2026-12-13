/* SPDX-License-Identifier: GPL-3.0-or-later
 * The pairing half of moonlight-common-c's PlatformCrypto.h with Mbed TLS.
 * The library has it for OpenSSL only: its Mbed TLS versions return "failed".
 * The Makefile renames those, so these are the ones that get linked. */
#include "app.h"

#include <stdlib.h>
#include <string.h>

#include <PlatformCrypto.h>
#include <mbedtls/aes.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/x509_crt.h>

struct _PLT_CERT { mbedtls_x509_crt crt; };
struct _PLT_PRIVATE_KEY { mbedtls_pk_context pk; };

static int rng(void *unused, unsigned char *out, size_t len)
{
    (void)unused;
    return net_random(out, len) == 0 ? 0 : MBEDTLS_ERR_PK_BAD_INPUT_DATA;
}

bool PltHashData(int algorithm, const unsigned char *in, size_t n, unsigned char *out, size_t *outlen)
{
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(
        algorithm == HASH_ALGORITHM_SHA256 ? MBEDTLS_MD_SHA256 : MBEDTLS_MD_SHA1);

    if (md == NULL || mbedtls_md(md, in, n, out) != 0)
        return false;
    *outlen = mbedtls_md_get_size(md);
    return true;
}

static bool ecb(int mode, const unsigned char *key, int keylen, const unsigned char *in, size_t n,
                unsigned char *out, size_t *outlen)
{
    mbedtls_aes_context aes;
    size_t i;
    int rc;

    if (keylen != 16 || n == 0 || n % 16 != 0)
        return false;
    mbedtls_aes_init(&aes);
    rc = mode == MBEDTLS_AES_ENCRYPT ? mbedtls_aes_setkey_enc(&aes, key, 128)
                                     : mbedtls_aes_setkey_dec(&aes, key, 128);
    for (i = 0; rc == 0 && i < n; i += 16)
        rc = mbedtls_aes_crypt_ecb(&aes, mode, in + i, out + i);
    mbedtls_aes_free(&aes);
    *outlen = n;
    return rc == 0;
}

bool PltEncryptAesEcb(const unsigned char *key, int keylen, const unsigned char *in, size_t n,
                      unsigned char *out, size_t *outlen)
{
    return ecb(MBEDTLS_AES_ENCRYPT, key, keylen, in, n, out, outlen);
}

bool PltDecryptAesEcb(const unsigned char *key, int keylen, const unsigned char *in, size_t n,
                      unsigned char *out, size_t *outlen)
{
    return ecb(MBEDTLS_AES_DECRYPT, key, keylen, in, n, out, outlen);
}

/* Mbed TLS wants PEM text with its final zero, the callers count without it. */
static unsigned char *with_zero(const char *pem, size_t n)
{
    unsigned char *text = pem != NULL && n > 0 && n < 65536 ? malloc(n + 1) : NULL;

    if (text != NULL) {
        memcpy(text, pem, n);
        text[n] = 0;
    }
    return text;
}

PPLT_CERT PltParsePemCertificate(const char *pem, size_t n)
{
    unsigned char *text = with_zero(pem, n);
    PPLT_CERT cert = text != NULL ? calloc(1, sizeof(*cert)) : NULL;

    if (cert != NULL) {
        mbedtls_x509_crt_init(&cert->crt);
        if (mbedtls_x509_crt_parse(&cert->crt, text, n + 1) != 0) {
            PltFreeCertificate(cert);
            cert = NULL;
        }
    }
    free(text);
    return cert;
}

void PltFreeCertificate(PPLT_CERT cert)
{
    if (cert != NULL)
        mbedtls_x509_crt_free(&cert->crt);
    free(cert);
}

bool PltGetCertSignature(PPLT_CERT cert, unsigned char **sig, size_t *n)
{
    const mbedtls_x509_buf *s = &cert->crt.MBEDTLS_PRIVATE(sig);

    if (s->len == 0 || (*sig = malloc(s->len)) == NULL)
        return false;
    memcpy(*sig, s->p, s->len);
    *n = s->len;
    return true;
}

PPLT_PRIVATE_KEY PltParsePemPrivateKey(const char *pem, size_t n)
{
    unsigned char *text = with_zero(pem, n);
    PPLT_PRIVATE_KEY key = text != NULL ? calloc(1, sizeof(*key)) : NULL;

    if (key != NULL) {
        mbedtls_pk_init(&key->pk);
        if (mbedtls_pk_parse_key(&key->pk, text, n + 1, NULL, 0, rng, NULL) != 0) {
            PltFreePrivateKey(key);
            key = NULL;
        }
    }
    if (text != NULL)
        mbedtls_platform_zeroize(text, n);
    free(text);
    return key;
}

void PltFreePrivateKey(PPLT_PRIVATE_KEY key)
{
    if (key != NULL)
        mbedtls_pk_free(&key->pk);
    free(key);
}

/* Both sides of GameStream pairing sign SHA-256 with RSA, PKCS#1 v1.5. */
bool PltSignData(PPLT_PRIVATE_KEY key, const unsigned char *data, size_t n, unsigned char **sig,
                 size_t *signlen)
{
    unsigned char hash[32];
    size_t hashlen;

    if (!PltHashData(HASH_ALGORITHM_SHA256, data, n, hash, &hashlen) ||
        (*sig = malloc(MBEDTLS_PK_SIGNATURE_MAX_SIZE)) == NULL)
        return false;
    if (mbedtls_pk_sign(&key->pk, MBEDTLS_MD_SHA256, hash, hashlen, *sig,
                        MBEDTLS_PK_SIGNATURE_MAX_SIZE, signlen, rng, NULL) != 0) {
        free(*sig);
        *sig = NULL;
        return false;
    }
    return true;
}

bool PltVerifySignature(PPLT_CERT cert, const unsigned char *data, size_t n,
                        const unsigned char *sig, size_t siglen)
{
    unsigned char hash[32];
    size_t hashlen;

    return PltHashData(HASH_ALGORITHM_SHA256, data, n, hash, &hashlen) &&
           mbedtls_pk_verify(&cert->crt.pk, MBEDTLS_MD_SHA256, hash, hashlen, sig, siglen) == 0;
}
