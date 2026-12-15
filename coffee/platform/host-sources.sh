# Linux cross builds for Windows and macOS. Coffee searches beside the
# importer before -I. Keep that layout with links in the private build
# directory and leave both the shared sources and the host adapters intact.
stage_host_sources() {
    local dest=$1 path
    shift
    # ln -s accepts missing targets. A dangling link could silently select
    # a different host from a later include directory.
    for path in "$@"; do
        if [[ $path != /* || ! -f $path || ! -r $path ]]; then
            echo "invalid host source: $path" >&2
            return 1
        fi
    done
    ln -s -- "$@" "$dest/"
}

stage_host_ir() {
    local dest=$1 ir=$2 adapter=$3 path
    local sources=("$adapter/host_io.cf")
    for path in "$ir"/*.cf; do
        [[ ${path##*/} == host_io.cf ]] || sources+=("$path")
    done
    mkdir "$dest" || return 1
    stage_host_sources "$dest" "${sources[@]}"
}

# Include the local importers of driver_host and cstr on every host.
stage_host_driver() {
    local dest=$1 driver=$2 adapter=$3
    stage_host_sources "$dest" "$driver/"{main,incr,incr_own,module_loans,scalar,wasm,wasm_module}.cf "$adapter/driver_host.cf"
}

# Both macOS tool sets supply std.platform.files under a different name.
stage_macos_files() {
    local dir=$1/std/src/platform/macos file=$2/platform_files.cf
    mkdir -p "$dir"
    if [[ ! -f $file || ! -r $file ]]; then
        echo "invalid host source: $file" >&2
        return 1
    fi
    ln -s -- "$file" "$dir/files.cf"
}
