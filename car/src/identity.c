/* SPDX-License-Identifier: GPL-3.0-or-later
 * The car's own certificate, which a paired PC recognises. Made once, kept in
 * data_dir, never logged. */
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mbedtls/bignum.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include <mbedtls/rsa.h>
#include <mbedtls/x509_crt.h>

char *client_cert_pem, *client_key_pem;

static int rng(void *unused, unsigned char *out, size_t len)
{
    (void)unused;
    return net_random(out, len) == 0 ? 0 : MBEDTLS_ERR_PK_BAD_INPUT_DATA;
}

static int load_pair(const char *cert_path, const char *key_path)
{
    struct buf cert = { 0 }, key = { 0 };
    mbedtls_x509_crt crt;
    mbedtls_pk_context pk;
    int ok;

    mbedtls_x509_crt_init(&crt);
    mbedtls_pk_init(&pk);
    ok = read_file(cert_path, &cert) == 0 && read_file(key_path, &key) == 0 && cert.len > 0 &&
         key.len > 0 &&
         mbedtls_x509_crt_parse(&crt, (unsigned char *)cert.data, cert.len + 1) == 0 &&
         mbedtls_pk_parse_key(&pk, (unsigned char *)key.data, key.len + 1, NULL, 0, rng, NULL) == 0 &&
         mbedtls_pk_check_pair(&crt.pk, &pk, rng, NULL) == 0;
    mbedtls_x509_crt_free(&crt);
    mbedtls_pk_free(&pk);
    if (!ok) {
        buf_free(&cert);
        buf_free(&key);
        return -1;
    }
    client_cert_pem = cert.data;
    client_key_pem = key.data;
    return 0;
}

static int make_pair(const char *cert_path, const char *key_path)
{
    static unsigned char cert[4096], key[4096];
    mbedtls_x509write_cert w;
    mbedtls_pk_context pk;
    unsigned char serial[16];
    int rc;

    mbedtls_x509write_crt_init(&w);
    mbedtls_pk_init(&pk);
    rc = net_random(serial, sizeof(serial));
    serial[0] = (unsigned char)((serial[0] & 0x7f) | 0x40);  /* positive, never short */
    if (rc == 0) rc = mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA));
    if (rc == 0) rc = mbedtls_rsa_gen_key(mbedtls_pk_rsa(pk), rng, NULL, 2048, 65537);
    if (rc == 0) {
        mbedtls_x509write_crt_set_version(&w, MBEDTLS_X509_CRT_VERSION_3);
        mbedtls_x509write_crt_set_md_alg(&w, MBEDTLS_MD_SHA256);
        mbedtls_x509write_crt_set_subject_key(&w, &pk);
        mbedtls_x509write_crt_set_issuer_key(&w, &pk);
        rc = mbedtls_x509write_crt_set_serial_raw(&w, serial, sizeof(serial));
    }
    if (rc == 0) rc = mbedtls_x509write_crt_set_subject_name(&w, "CN=NVIDIA GameStream Client");
    if (rc == 0) rc = mbedtls_x509write_crt_set_issuer_name(&w, "CN=NVIDIA GameStream Client");
    /* Fixed dates: the car's clock runs days behind. */
    if (rc == 0) rc = mbedtls_x509write_crt_set_validity(&w, "20260101000000", "20460101000000");
    if (rc == 0) rc = mbedtls_x509write_crt_pem(&w, cert, sizeof(cert), rng, NULL);
    if (rc == 0) rc = mbedtls_pk_write_key_pem(&pk, key, sizeof(key));
    if (rc == 0) rc = write_file(key_path, key, strlen((char *)key), 0600);
    if (rc == 0) rc = write_file(cert_path, cert, strlen((char *)cert), 0600);
    mbedtls_x509write_crt_free(&w);
    mbedtls_pk_free(&pk);
    memset(key, 0, sizeof(key));
    return rc;
}

int identity_load(char *err, size_t errlen)
{
    char cert_path[512], key_path[512];
    long long t = now_us();
    int rc;

    if (client_cert_pem != NULL)
        return 0;
    if (net_init(err, errlen) != 0)
        return -1;
    snprintf(cert_path, sizeof(cert_path), "%s/client.pem", data_dir);
    snprintf(key_path, sizeof(key_path), "%s/key.pem", data_dir);
    if (load_pair(cert_path, key_path) == 0) {
        say("identity=loaded");
        return 0;
    }
    rc = make_pair(cert_path, key_path);
    if (rc == 0)
        rc = load_pair(cert_path, key_path);
    say("identity=%s rc:%d ms:%lld", rc == 0 ? "created" : "failed", rc, (now_us() - t) / 1000);
    if (rc != 0)
        snprintf(err, errlen, "The car's certificate could not be made (%d).", rc);
    return rc == 0 ? 0 : -1;
}
