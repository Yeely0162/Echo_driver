#!/bin/sh

DEVICE_NAME="SW42000 Multi-Touch Touchscreen"
LOG_FILE="/tmp/sw42000_cursor.log"

log_message() {
    echo "$(date '+%Y-%m-%d %H:%M:%S') - $1" >> "$LOG_FILE"
}

find_touch_device() {
    for device in /dev/input/event*
    do
        if [ -e "$device" ]; then

            event_name=${device##*/}

            device_name=$(cat "/sys/class/input/$event_name/device/name" 2>/dev/null)

            echo "$device_name" | grep -q "SW42000"

            if [ $? -eq 0 ]; then
                echo "$device"
                return 0
            fi
        fi
    done

    return 1
}

hide_cursor() {
    killall unclutter 2>/dev/null

    unclutter -idle 0 -root &

    log_message "Mouse cursor hidden"
}

show_cursor() {
    killall unclutter 2>/dev/null

    log_message "Mouse cursor shown"
}

monitor_touch() {

    device=$1
    touch_active=0

    log_message "Starting touch monitoring on $device"

    evtest "$device" | while read line
    do

        echo "$line" | grep -q "BTN_TOOL_FINGER"

        if [ $? -eq 0 ]; then

            echo "$line" | grep -q "value 1"

            if [ $? -eq 0 ] && [ "$touch_active" -eq 0 ]; then

                hide_cursor
                touch_active=1
            fi

            echo "$line" | grep -q "value 0"

            if [ $? -eq 0 ] && [ "$touch_active" -eq 1 ]; then

                show_cursor
                touch_active=0
            fi
        fi
    done
}

main() {

    log_message "SW42000 cursor control script started"

    command -v evtest >/dev/null 2>&1

    if [ $? -ne 0 ]; then
        echo "Error: evtest not found"
        exit 1
    fi

    command -v unclutter >/dev/null 2>&1

    if [ $? -ne 0 ]; then
        echo "Error: unclutter not found"
        exit 1
    fi

    touch_device=$(find_touch_device)

    if [ $? -ne 0 ] || [ -z "$touch_device" ]; then
        echo "Error: SW42000 touchscreen device not found"
        exit 1
    fi

    echo "Found touchscreen device: $touch_device"

    monitor_touch "$touch_device"
}

trap 'show_cursor; log_message "Script terminated"; exit 0' INT TERM

main "$@"