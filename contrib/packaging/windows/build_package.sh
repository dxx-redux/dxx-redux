#!/bin/bash
set -x

# Version tag of HEAD without the "v", or else the commit hash
version=$(git tag --points-at HEAD --list "v*" | head -n 1)
version=${version#v}
if [ -z "$version" ]; then
    version=$(git rev-parse --short HEAD)
fi

build_app() {
    builddir="$1"
    name="$2"
    prettyname="$3"
    
    zipfilename="${prettyname}-win-${version}.zip"
    outdir="${prettyname}"
    tmpdir="packagetemp"
    inipath="${name:0:2}/${name:0:3}-default.ini"
    
    # Have to bundle in separate directory because of case-insensitivity clashes
    mkdir ${tmpdir}
    cd ${tmpdir}
    
    mkdir ${outdir}
    mkdir ${outdir}/demos
    mkdir ${outdir}/missions
    mkdir ${outdir}/screenshots

    # Copy executable and libraris
    cp ../${builddir}/${name}.exe ${outdir}/
    
    # Copy in .dlls the old fashioned way. This assumes all the needed DLLs are 
    # ones from the mingw32/mingw64 installation
    ntldd -R ${outdir}/${name}.exe |grep -i $MSYSTEM |sort |awk '{print $3}' |while read -r dll; do cp -p "`cygpath -u "${dll}"`" ${outdir}/; done

    # SDL2 is dynamically loaded and dynamically loads SDL3, which requires libiconv
    dlldir="/`echo $MSYSTEM|tr A-Z a-z`/bin"
    cp -p $dlldir/{libiconv-?,SDL[23]}.dll $outdir/

    # Copy in other resources
    cp ../COPYING.txt ${outdir}/
    cp ../${inipath} ${outdir}/
        
    # zip up and output to top level dir
    zip -r -X ../${zipfilename} ${outdir}
    
    cd ..
    
    rm -rf ${tmpdir}
}

build_app "buildd1/main" "d1x-redux" "D1X-Redux"
build_app "buildd2/main" "d2x-redux" "D2X-Redux"

# Clean up

