#!/usr/bin/env bash
# Downloads 10 random AI-generated faces (people who do not exist) for the 10 Mateo Choir singers.
# Faces already present in Resources/faces are kept, so you can commit your own photos
# as Resources/faces/face_0.jpg ... face_9.jpg (0-4 female singers, 5-9 male singers).
set -u
mkdir -p Resources/faces
genders=(female female female female female male male male male male)

is_image() {
  local f="$1"
  [ -s "$f" ] || return 1
  [ "$(wc -c < "$f")" -gt 10000 ] || return 1
  local magic
  magic=$(head -c 3 "$f" | od -An -tx1 | tr -d ' \n')
  [ "$magic" = "ffd8ff" ] || [ "${magic:0:4}" = "8950" ]
}

count=0
for i in $(seq 0 9); do
  out="Resources/faces/face_$i.jpg"
  if is_image "$out"; then count=$((count+1)); continue; fi
  g=${genders[$i]}
  for attempt in 1 2 3; do
    curl -sSL --max-time 30 -A "Mozilla/5.0 (MateoChoir build)" -o "$out.tmp" \
      "https://fakeface.rest/face/view?gender=$g&minimum_age=20&maximum_age=45" || true
    if is_image "$out.tmp"; then mv "$out.tmp" "$out"; count=$((count+1)); break; fi
    curl -sSL --max-time 30 -A "Mozilla/5.0 (MateoChoir build)" -o "$out.tmp" \
      "https://thispersondoesnotexist.com/" || true
    if is_image "$out.tmp"; then mv "$out.tmp" "$out"; count=$((count+1)); break; fi
    sleep 3
  done
  rm -f "$out.tmp"
  sleep 2
done
echo "Singer faces ready: $count/10 (missing ones are downloaded by the plugin on first open)"
exit 0
