#!/usr/bin/env python3
"""Provision a Heltec bridge configuration image or send an authenticated update."""

import argparse
import csv
import getpass
import hashlib
import http.client
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PORT = 8080
SLOT_SIZE = 0x300000
CONFIG_SIZE = 0xE000
DOMAIN = "bridge-ota-v1"


def public_key(path):
    der = subprocess.check_output(
        ["openssl", "ec", "-pubin", "-in", str(path), "-pubout", "-outform", "DER"],
        stderr=subprocess.PIPE,
    )
    # SubjectPublicKeyInfo with id-ecPublicKey and prime256v1 OIDs.
    p256_prefix = bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d03010703420004")
    if len(der) != 91 or not der.startswith(p256_prefix):
        raise ValueError("Provide an uncompressed P-256 public key")
    return der


def config_rows(key, settings):
    ssid, wifi, host, port, user, password = settings
    for label, value, limit in [
        ("Wi-Fi SSID", ssid, 32), ("Wi-Fi password", wifi, 64),
        ("MQTT host", host, 253), ("MQTT username", user, 127),
        ("MQTT password", password, 127),
    ]:
        if any(c in value for c in "\r\n\0") or len(value.encode()) > limit:
            raise ValueError(f"Invalid {label} (maximum {limit} UTF-8 bytes)")
    if not ssid or ssid == "CHANGE_ME" or not host or not 1 <= int(port) <= 65535:
        raise ValueError("Wi-Fi SSID, MQTT host and a valid MQTT port are required")
    return [
        ("key", "type", "encoding", "value"), ("bridge", "namespace", "", ""),
        ("ssid", "data", "string", ssid), ("wifi_pass", "data", "string", wifi),
        ("mqtt_host", "data", "string", host), ("mqtt_port", "data", "u16", int(port)),
        ("mqtt_user", "data", "string", user), ("mqtt_pass", "data", "string", password),
        ("ota_pub", "data", "hex2bin", key.hex()),
    ]


def provision(args):
    key = public_key(args.public_key)
    rows = config_rows(key, (
        input("Wi-Fi SSID: "), getpass.getpass("Wi-Fi password: "),
        input("MQTT host: "), input("MQTT port [1883]: ") or "1883",
        input("MQTT username (blank if unused): "), getpass.getpass("MQTT password: "),
    ))
    with tempfile.TemporaryDirectory(prefix="bridge-config-") as directory:
        work = Path(directory)
        with (work / "settings.csv").open("w", encoding="utf-8", newline="") as stream:
            csv.writer(stream).writerows(rows)
        result = subprocess.run(
            [sys.executable, "-m", "esp_idf_nvs_partition_gen",
             "generate", "settings.csv", "config.bin", hex(CONFIG_SIZE)],
            cwd=work, capture_output=True,
        )
        if result.returncode or (work / "config.bin").stat().st_size != CONFIG_SIZE:
            raise ValueError("Could not generate the NVS image. Check the input and install "
                             "esp-idf-nvs-partition-gen for this Python.")
        with (work / "config.bin").open("rb") as source:
            with private_output(args.output) as output:
                shutil.copyfileobj(source, output)
    print(f"Wrote {args.output} (contains Wi-Fi and MQTT credentials)")


def private_output(path):
    fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    return os.fdopen(fd, "wb")


def status(host):
    connection = http.client.HTTPConnection(host, PORT, timeout=5)
    try:
        connection.request("GET", "/ota/status")
        response = connection.getresponse()
        if response.status != 200:
            raise ValueError(f"Bridge status returned HTTP {response.status}")
        return json.loads(response.read(4096))
    finally:
        connection.close()


def upload(args):
    with args.image.open("rb") as source:
        image = source.read(SLOT_SIZE + 1)
    if not 0 < len(image) <= SLOT_SIZE or image[0] != 0xE9:
        raise ValueError("Supply an ESP application-only image that fits the OTA slot")
    before = status(args.host)
    challenge = before.get("challenge", "")
    if before.get("state") != "running" or not re.fullmatch("[0-9a-f]{64}", challenge):
        raise ValueError("Bridge is busy or did not provide a valid OTA challenge")
    digest = hashlib.sha256(image).hexdigest()
    signature = subprocess.check_output(
        ["openssl", "dgst", "-sha256", "-sign", str(args.private_key)],
        input=f"{DOMAIN}:{challenge}:{digest}".encode("ascii"),
    )
    connection = http.client.HTTPConnection(args.host, PORT, timeout=100)
    try:
        connection.request("POST", "/ota/upload", image, headers={
            "Content-Type": "application/octet-stream",
            "X-OTA-Challenge": challenge,
            "X-OTA-SHA256": digest,
            "X-OTA-Signature": signature.hex(),
            "Connection": "close",
        })
        response = connection.getresponse()
        message = response.read(4096).decode(errors="replace").strip()
        if response.status != 202:
            raise ValueError(f"Upload rejected (HTTP {response.status}): {message}")
        print(f"Update staged. Previous slot: {before['running']}.")
        print(f"Check the new slot and trial result with: python3 {sys.argv[0]} status {args.host}")
    finally:
        connection.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    configure = actions.add_parser("provision", help="Create a device configuration for USB")
    configure.add_argument("public_key", type=Path)
    configure.add_argument("output", type=Path)
    show = actions.add_parser("status", help="Show the running slot and update state")
    show.add_argument("host")
    send = actions.add_parser("upload", help="Sign and send an application image")
    send.add_argument("host")
    send.add_argument("image", type=Path)
    send.add_argument("private_key", type=Path)
    args = parser.parse_args()
    try:
        if args.action == "provision":
            provision(args)
        elif args.action == "status":
            print(json.dumps(status(args.host), indent=2))
        else:
            upload(args)
    except (OSError, ValueError, TypeError, http.client.HTTPException, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
