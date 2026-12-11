//
// Aonbharr - The File Server and Edge
//
// Copyright (C) 2026 Tom Cully <mail@tomcully.com>
// Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
//

#pragma once

// Certificates for a listener under test, made with OpenSSL itself, as an operator's are: self-signed,
// for localhost, good for an hour. A client trusts one by naming its file.

#include <gtest/gtest.h>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <filesystem>
#include <memory>
#include <string>

#include "dannan/listen/certificates.h"

namespace aonbharr::test {

using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;

inline Key ml_dsa_key() { return Key(EVP_PKEY_Q_keygen(nullptr, nullptr, "ML-DSA-65"), EVP_PKEY_free); }
inline Key ecdsa_key() { return Key(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-256"), EVP_PKEY_free); }

// Writes `name`.crt and `name`.key under `directory`.
inline dannan::listen::CertificatePaths write_self_signed(const std::filesystem::path& directory, const std::string& name, const Key& key) {
  EXPECT_TRUE(key) << "the key could not be made";
  const std::unique_ptr<X509, decltype(&X509_free)> made(X509_new(), X509_free);
  X509_set_version(made.get(), X509_VERSION_3);
  ASN1_INTEGER_set(X509_get_serialNumber(made.get()), 1);
  X509_gmtime_adj(X509_getm_notBefore(made.get()), -60);
  X509_gmtime_adj(X509_getm_notAfter(made.get()), 3600);
  auto* subject = X509_get_subject_name(made.get());
  X509_NAME_add_entry_by_txt(subject, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char*>("localhost"), -1, -1, 0);
  X509_set_issuer_name(made.get(), subject);
  X509_set_pubkey(made.get(), key.get());
  X509V3_CTX context;
  X509V3_set_ctx_nodb(&context);
  X509V3_set_ctx(&context, made.get(), made.get(), nullptr, nullptr, 0);
  const std::unique_ptr<X509_EXTENSION, decltype(&X509_EXTENSION_free)> names(X509V3_EXT_conf_nid(nullptr, &context, NID_subject_alt_name, "DNS:localhost"),
                                                                              X509_EXTENSION_free);
  X509_add_ext(made.get(), names.get(), -1);
  // ML-DSA takes the message whole, with no digest beside it.
  EXPECT_GT(X509_sign(made.get(), key.get(), EVP_PKEY_is_a(key.get(), "ML-DSA-65") ? nullptr : EVP_sha256()), 0);

  const dannan::listen::CertificatePaths paths{directory / (name + ".crt"), directory / (name + ".key"), {}};
  const auto file = [](const std::filesystem::path& path) { return std::unique_ptr<BIO, decltype(&BIO_free)>(BIO_new_file(path.c_str(), "w"), BIO_free); };
  EXPECT_EQ(PEM_write_bio_X509(file(paths.chain).get(), made.get()), 1);
  EXPECT_EQ(PEM_write_bio_PrivateKey(file(paths.key).get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr), 1);
  return paths;
}

}  // namespace aonbharr::test
