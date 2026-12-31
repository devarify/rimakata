"""Ambil sertifikat akar yang dibutuhkan dari cacert.pem (Mozilla). Pakai: make_roots.py cacert.pem src/roots.c"""
import re, sys
WANT = ["GTS Root R1", "GTS Root R2", "GTS Root R3", "GTS Root R4", "GlobalSign Root CA", "GlobalSign ECC Root CA - R5",
        "GlobalSign Root CA - R3", "GlobalSign Root CA - R6", "ISRG Root X1", "ISRG Root X2", "DigiCert Global Root G2",
        "DigiCert Global Root G3", "SSL.com TLS ECC Root CA 2022", "SSL.com TLS RSA Root CA 2022",
        "SSL.com Root Certification Authority ECC", "SSL.com Root Certification Authority RSA", "USERTrust ECC Certification Authority",
        "USERTrust RSA Certification Authority", "Sectigo Public Server Authentication Root E46",
        "Sectigo Public Server Authentication Root R46", "Amazon Root CA 1", "Amazon Root CA 2", "Amazon Root CA 3", "Amazon Root CA 4",
        "Starfield Services Root Certificate Authority - G2"]
text = open(sys.argv[1], encoding="utf-8").read()
found = dict(re.findall(r"\n([^\n]+)\n=+\n(?:#[^\n]*\n)*(-----BEGIN CERTIFICATE-----.+?-----END CERTIFICATE-----)", text, re.S))
have = [n for n in WANT if n in found]
print("tidak ada di daftar Mozilla:", [n for n in WANT if n not in found])
out = ['/* Dibuat oleh tools/make_roots.py dari daftar Mozilla (MPL 2.0). */', '#include <stddef.h>',
       'extern const char rk_roots[];', 'extern const size_t rk_roots_size;', 'const char rk_roots[] =']
for n in have:
    out.append(f"    /* {n} */")
    out += [f'    "{l}\\n"' for l in found[n].splitlines()]
out[-1] += ";"
out.append("const size_t rk_roots_size = sizeof(rk_roots);")
open(sys.argv[2], "w", newline="\n").write("\n".join(out) + "\n")
print(len(have), "sertifikat")
