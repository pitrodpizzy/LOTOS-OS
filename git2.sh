
cat << 'EOF' > .gitignore
*.o
*.bin
*.img
*.elf
build/
EOF
git config --global http.postBuffer 524288000
git config --global credential.helper store
git add -f *.iso 2>/dev/null || true
