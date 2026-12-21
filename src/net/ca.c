#include "_net.h"

// From https://curl.se/docs/caextract.html
const uint8_t net_ca_bundle[] = {
#embed "../../resources/certs/cacert.pem"
};
const size_t net_ca_bundle_size = sizeof(net_ca_bundle);

// Same as Python
static const char* const net_ca_system_paths[] = {
#if PLAT_OS == PLAT_OS_LINUX
    // Debian/Ubuntu/Gentoo etc.
    "/etc/ssl/certs/ca-certificates.crt",
    // Fedora/RHEL 6
    "/etc/pki/tls/certs/ca-bundle.crt",
    // OpenSUSE
    "/etc/ssl/ca-bundle.pem",
    // OpenELEC
    "/etc/pki/tls/cacert.pem",
    // CentOS/RHEL 7
    "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",
    // Alpine Linux
    "/etc/ssl/cert.pem",
#elif PLAT_OS == PLAT_OS_MACOS
    // Homebrew
    "/opt/homebrew/etc/ca-certificates/cert.pem",
    "/usr/local/etc/openssl/cert.pem",
    // MacPorts
    "/opt/local/etc/openssl/cert.pem",
    "/opt/local/share/curl/curl-ca-bundle.crt",
    // Standard, maybe outdated
    "/etc/ssl/cert.pem",
#endif
    NULL,
};

const char* net_ca_system_path() {
    for(size_t i = 0; net_ca_system_paths[i] != NULL; i++) {
        plat_path_t* path = plat_path_init(net_ca_system_paths[i]);
        const bool exists = plat_path_is_file(path);
        plat_path_free(path);
        if(exists) return net_ca_system_paths[i];
    }
    return NULL;
}
