#!/bin/sh
# Keep the two copies of Model_Variables.h identical.
#   tools/sync_model_variables.sh        compare only
#   tools/sync_model_variables.sh cal    calibration copy -> car (after calibrating)
#   tools/sync_model_variables.sh car    car copy -> calibration tool
cd "$(dirname "$0")/.." || exit 1
CAR=RC_Vehicle_Brushless_Motor/Model_Variables.h
CAL=RC_Brushless_Motor_Steering_Calibration/Model_Variables.h
case "$1" in
  cal) cp "$CAL" "$CAR" && echo "Copied calibration tool -> car" ;;
  car) cp "$CAR" "$CAL" && echo "Copied car -> calibration tool" ;;
  "")  ;;
  *)   echo "usage: $0 [cal|car]"; exit 2 ;;
esac
if cmp -s "$CAR" "$CAL"; then
  echo "Model_Variables.h: the two copies match"
else
  echo "Model_Variables.h: the two copies DIFFER"
  echo "  after calibrating:  tools/sync_model_variables.sh cal"
  diff "$CAL" "$CAR" | head -20
  exit 1
fi
