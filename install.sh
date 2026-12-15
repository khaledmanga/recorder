#!/bin/bash
set -e
curl -fsSL "https://khaledmanga.github.io/recorder/public.key" | gpg --yes --dearmor -o /usr/share/keyrings/tsnap.gpg
echo "deb [signed-by=/usr/share/keyrings/tsnap.gpg] https://khaledmanga.github.io/recorder ./" > /etc/apt/sources.list.d/tsnap.list
apt-get update && apt-get install -y tsnap
