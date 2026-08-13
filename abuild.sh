#!/bin/bash
#
# A simple helper script to build OpenVPN
#
# Copyright (C) 2020-2025 Alkira Inc. All Rights Reserved.
#
set -e

USAGE="$(basename "$0") [options]

options:
    build           Build
    dist DEST       Copy built artifact to the specified destination
    version         Show the current build version
    superclean      Restore the workspace to the \"clean\" state by removing all generated files"


MINE=`readlink -f $0`
ROOT=`dirname $MINE`
TIMESTAMP=`date -R`

#
# The format of the version is following semantic versioning. We will
# use the extra version to identify our build.
#
VERSION=`git describe --tags --dirty`

ARCH=`uname -m`
OBJ_DIR="obj-$ARCH"
PKG_DIR="$(readlink -f $OBJ_DIR)/dist_openvpn"
PACKAGE="alkira-openvpn-${VERSION}.tar.gz"

# Debian package variables
DEB_NAME="openvpn"
DEB_VERSION=$(git describe --dirty --long --abbrev=8 | sed 's/^v//')
DEB_PKG_DIR="$(readlink -f package)"

#
# S3_URI needs to be used with AWSCLI. S3_URL could be used to
# download package anywhere inside the VPN.
#
DEB_BUCKET_S3_URI="s3://downloads.alkira2.net/packages/csn"
DEB_BUCKET_S3_URL="https://s3.us-east-1.amazonaws.com/downloads.alkira2.net/packages/csn"


#
# @brief setup additional required packages to build
#
function do_setup()
{
    sudo apt-get install libssl-dev liblzo2-dev libpam0g-dev libsystemd-dev -y
}

#
# @brief Build openvpn
#
function do_build()
{
    #
    # Create the obj directory to get the build going.
    #
    [ -d $OBJ_DIR ] || mkdir $OBJ_DIR

    #
    # We just follow the standard build steps described in INSTALL
    #
    echo "1.Bootstraping..."
    autoreconf -i -v -f

    #
    # The configure options could be tweaked and changed in the future as
    # well.
    #
    echo "2.Configuring..."
    cd $OBJ_DIR
    ../configure --enable-systemd CFLAGS="-g -O0"

    #
    # Build and stage all binaries
    #
    echo "3.Building..."
    make V=1 -j16 > build.log 2>&1

    if [ $? -ne 0 ]; then
        echo "ERROR: Build failed, please check ${OBJ_DIR}/build.log"
    fi

    make install DESTDIR=$PKG_DIR > install.log 2>&1
    make install DESTDIR=$DEB_PKG_DIR >> install.log 2>&1

    if [ $? -ne 0 ]; then
        echo "ERROR: Package failed, please check ${OBJ_DIR}/install.log"
    fi

    # Grab the config files
    mkdir -p $PKG_DIR/lib/systemd/system/
    cp ../distro/systemd/openvpn-client@.service.in $PKG_DIR/lib/systemd/system/openvpn-client@.service
    cp ../distro/systemd/openvpn-server@.service.in $PKG_DIR/lib/systemd/system/openvpn-server@.service

    # Let's create the dist package
    echo "4.Packaging..."
    echo "openvpn           ${VERSION}" > $PKG_DIR/VERSION

    tar czvf $PACKAGE dist_openvpn > /dev/null 2>&1

    local package_file=`readlink -f $PACKAGE`

    if [ $? -eq 0 ]; then
        echo "Find OpenVPN package at '${package_file}'"
    fi
}


#
# @brief Copy the artifact to the specificed directory
#
# This function could be used to copy the built artifact to the
# specified location. It's very useful for Jenkins server or creating
# image
#
function dist()
{
    if [ -z $1 ]; then
        echo "$USAGE" >&2
        exit 1
    fi

    local dest_dir=$1

    if [ ! -d $dest_dir ]; then
        echo "$0: ERROR: dest directory \"${dest_dir}\" doesn't exist."
        exit 1
    fi

    if [ ! -f $OBJ_DIR/$PACKAGE ]; then
        echo "$0: ERROR: failed to locate '$OBJ_DIR/$PACKAGE'"
        exit 1
    fi

    #
    # Calculate the version string and record it in the version file
    #
    if [ -f $dest_dir/VERSION ]; then
        echo "$0: Found exisiting version file, clean it up"
        sed -i '/openvpn/d' $dest_dir/VERSION
    fi

    echo "openvpn           ${VERSION}" >> $dest_dir/VERSION

    #
    # Remove any existing openvpn packages first
    #
    echo "$0: cleaning up existing openvpn packages in '$dest_dir'"
    rm -rf $dest_dir/alkira-openvpn-*.tar.gz

    cp $OBJ_DIR/$PACKAGE $dest_dir
    echo "$0: package '$PACKAGE' was installed at '$dest_dir'"
}


#
# @brief Build debian (.deb) packages
#
function do_build_deb()
{
    echo "==> Creating Debian Package"
    cd $ROOT
    rm -fr deb
    cd package

    echo " -> Copying configs"
    cp -fr usr/local/lib/systemd/system/openvpn-server@.service debian
    cp -fr usr/local/lib/systemd/system/openvpn-client@.service debian

    echo " -> Generating Debian changelog"
    cp debian/changelog.in debian/changelog
    sed -i "s|@DEB_VERSION@|${DEB_VERSION}|" debian/changelog
    sed -i "s|@TIMESTAMP@|${TIMESTAMP}|" debian/changelog

    echo " -> Building Debian package"
    dpkg-buildpackage -uc -us --build=binary --no-check-builddeps -sa

    echo " -> Move packages to deb directory"
    cd $ROOT
    mkdir -p deb
    mv *.deb *.changes *.buildinfo deb/

    echo "==> DONE"
    return
}

#
# @brief Publish the built deb packages to S3 bucket
#
# Based on the Debian package release type "nightly, or "release", we
# published Debian package accordingly.
#
function do_publish()
{
    local deb_release_type="dev"

    [ ! -z $1 ] && deb_release_type="$1"
    [ ! -d "deb" ] && echo "ERROR: 'deb' directory doesn't exist." && exit 1

    echo "==> Publishing debian packages to S3 bucket ($deb_release_type)"
    aws --profile akinfra-csn-publisher s3 cp ./deb \
        $DEB_BUCKET_S3_URI/$DEB_NAME/$deb_release_type/$DEB_VERSION/ \
        --recursive

    if [ "$deb_release_type" == "nightly" ] || [ "$deb_release_type" == "release" ]; then
        echo "${DEB_BUCKET_S3_URL}/${DEB_NAME}/${deb_release_type}/${DEB_VERSION}/${DEB_NAME}_${DEB_VERSION}_amd64.deb" > deb/LATEST
        aws --profile akinfra-csn-publisher s3 cp deb/LATEST \
            $DEB_BUCKET_S3_URI/$DEB_NAME/$deb_release_type/
    fi

    return 0
}


#
# Based on arguments, decide what to do
#
case $1 in
    build)
        do_build
        exit 0
        ;;
    deb)
        # Build and create debian package
        do_build_deb
        exit 0
        ;;
    publish)
        # Publish package to S3 bucket
        do_publish $2
        exit 0
        ;;
    dist)
        dist $2
        exit 0
        ;;
    version)
        echo "${VERSION}"
        exit 0
        ;;
    setup)
        do_setup
        exit 0
        ;;
    superclean)
        git clean -x -d -f
        exit
        ;;
    help)
        echo "$USAGE" >&2
        exit 1
        ;;
    *)
        echo "$USAGE" >&2
        exit 1
        ;;
esac
