
#!/bin/bash

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

# Recording state
RECORDING=0
LOG_FILE=""

# Save original terminal output
SAVED_STDOUT=""
SAVED_STDERR=""

# Record command before execution
_record_command() {
    if [[ "$RECORDING" -ne 1 ]]; then
        return
    fi

    case "$BASH_COMMAND" in
        l_stop|l_stop\ *|_record_command|_record_command\ *)
            return
            ;;
    esac

    printf '%s' "$BASH_COMMAND" | "$SCRIPT_DIR/main" append "$LOG_FILE" COMMAND
}

# Start recording
l_start() {
    local file_name="$1"

    if [[ -z "$file_name" ]]; then
        echo "Usage: l+ <filename>"
        return 1
    fi

    if [[ "$RECORDING" -eq 1 ]]; then
        echo "Recorder is already running."
        return 1
    fi

    if ! touch "$file_name"; then
        echo "Cannot create log file: $file_name"
        return 1
    fi

    LOG_FILE="$file_name"

    # Save current stdout and stderr
    exec {SAVED_STDOUT}>&1
    exec {SAVED_STDERR}>&2

    # Start recording
    RECORDING=1

    "$SCRIPT_DIR/main" start "$LOG_FILE"

    # Capture stdout and stderr
    exec > >("$SCRIPT_DIR/main" tee "$LOG_FILE") 2>&1

    # Capture commands
    trap '_record_command' DEBUG

    echo "Recording started: $LOG_FILE"
}

# Stop recording
l_stop() {
    if [[ "$RECORDING" -eq 0 ]]; then
        echo "Recorder is not running."
        return 1
    fi

    # Disable command capture
    trap - DEBUG

    RECORDING=0

    # Restore stdout and stderr
    exec 1>&"$SAVED_STDOUT"
    exec 2>&"$SAVED_STDERR"

    # Close saved descriptors
    exec {SAVED_STDOUT}>&-
    exec {SAVED_STDERR}>&-

    "$SCRIPT_DIR/main" stop "$LOG_FILE"

    echo "Recording stopped: $LOG_FILE"

    LOG_FILE=""
}

# Short commands
alias l+='l_start'
alias l-='l_stop'
