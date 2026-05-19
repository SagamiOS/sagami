#!/usr/bin/env sh
set -eu

# Navigate to the project root directory
CDPATH="" cd -- "$(dirname -- "$0")/.."

KEYS_DIR="keys"
KEY_NAME="${KEYS_DIR}/db"

# Colors for output
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m' # No Color

generate_keys() {
    if [ -f "${KEY_NAME}.key" ] && [ -f "${KEY_NAME}.crt" ]; then
        echo -e "${YELLOW}Secure Boot keys already exist in the '${KEYS_DIR}' directory.${NC}"
        return 0
    fi

    echo -e "${BLUE}Generating Secure Boot signing keys...${NC}"
    mkdir -p "${KEYS_DIR}"

    # Generate a private key and a self-signed certificate (valid for 10 years)
    openssl req -new -x509 -newkey rsa:2048 \
        -keyout "${KEY_NAME}.key" \
        -out "${KEY_NAME}.crt" \
        -nodes -days 3650 \
        -subj "/CN=SagamiOS Custom Secure Boot Key/"

    # Convert the public certificate to DER format for UEFI BIOS enrollment
    openssl x509 -in "${KEY_NAME}.crt" -outform DER -out "${KEY_NAME}.der"

    echo -e "${GREEN}Keys generated successfully!${NC}"
    echo -e "  - Private Key:  ${KEY_NAME}.key (Keep this secret!)"
    echo -e "  - Certificate:  ${KEY_NAME}.crt"
    echo -e "  - UEFI Import:  ${KEY_NAME}.der (Copy this to a USB drive to enroll in UEFI db)${NC}"
}

sign_efi() {
    EFI_FILE="$1"

    if [ ! -f "${EFI_FILE}" ]; then
        echo -e "${RED}Error: File '${EFI_FILE}' not found.${NC}"
        exit 1
    fi

    if [ ! -f "${KEY_NAME}.key" ] || [ ! -f "${KEY_NAME}.crt" ]; then
        echo -e "${RED}Error: Signing keys not found. Run key generation first:${NC}"
        echo "  $0 gen-keys"
        exit 1
    fi

    if ! command -v sbsign >/dev/null 2>&1; then
        echo -e "${RED}Error: 'sbsigntool' is not installed.${NC}"
        echo "Install it via: sudo apt install -y sbsigntool"
        exit 1
    fi

    echo -e "${BLUE}Signing ${EFI_FILE}...${NC}"
    sbsign --key "${KEY_NAME}.key" --cert "${KEY_NAME}.crt" --output "${EFI_FILE}" "${EFI_FILE}"
    echo -e "${GREEN}Successfully signed ${EFI_FILE}!${NC}"
}

show_help() {
    echo "Usage:"
    echo "  $0 gen-keys           Generate custom UEFI Secure Boot keys"
    echo "  $0 sign <efi_file>    Sign an EFI binary with the generated keys"
    echo "  $0 help               Show this help message"
}

if [ $# -lt 1 ]; then
    show_help
    exit 1
fi

COMMAND="$1"
case "${COMMAND}" in
    gen-keys)
        generate_keys
        ;;
    sign)
        if [ $# -lt 2 ]; then
            echo -e "${RED}Error: Please specify the EFI file to sign.${NC}"
            show_help
            exit 1
        fi
        sign_efi "$2"
        ;;
    help|*)
        show_help
        ;;
esac
