#!/usr/bin/env bash
# Host tests only. No APK or Android device is required.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
compiler=c++
javac_path=javac
java_path=java
if [[ -n "${CXX:-}" ]]; then compiler=$CXX; fi
if [[ -n "${JAVA_HOME:-}" ]]; then
    javac_path="$JAVA_HOME/bin/javac"
    java_path="$JAVA_HOME/bin/java"
fi
for source in tests/*_test.cpp; do
    binary="$out/$(basename "$source" .cpp)"
    "$compiler" -std=c++17 -O2 -pthread "$source" -o "$binary"
    "$binary"
done
python3 -m unittest discover -s tests -p 'test_*.py'
sources=app/src/main/java/com/neonrush/game
"$javac_path" --release 17 -encoding UTF-8 -d "$out" \
    "$sources/GyroSteeringMath.java" "$sources/TouchControlState.java" "$sources/UpdateManifest.java" \
    "$sources/RaceHistory.java" "$sources/TrackCatalog.java" tests/RaceHistoryTest.java \
    "$sources/Career.java" "$sources/DailyChallenge.java" "$sources/Progression.java" \
    tests/GyroSteeringMathTest.java tests/TouchControlStateTest.java tests/UpdateManifestTest.java \
    tests/FeatureProgressionTest.java
for test in com.neonrush.game.RaceHistoryTest GyroSteeringMathTest TouchControlStateTest UpdateManifestTest com.neonrush.game.FeatureProgressionTest; do
    "$java_path" -cp "$out" "$test"
done
