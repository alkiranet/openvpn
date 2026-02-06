#!/bin/bash
#
# A simple helper script to build OpenVPN
#
# Copyright (C) 2020 Alkira Inc. All Rights Reserved.
#
set -e

USAGE="$(basename "$0") [options]

options:
    build           Build
    dist DEST       Copy built artifact to the specified destination
    archive DEST    Archive the build artifact and all logs
    version         Show the current build version
    superclean      Restore the workspace to the \"clean\" state by removing all generated files"


#
# The format of the version is following semantic versioning. We will
# use the extra version to identify our build.
#
VERSION=`git describe --tags --dirty`

ARCH=`uname -m`
OBJ_DIR="obj-$ARCH"
PKG_DIR="$(readlink -f $OBJ_DIR)/dist_openvpn"
PACKAGE="alkira-openvpn-${VERSION}.tar.gz"

#
# @brief setup additional required packages to build
#
function do_setup()
{
    sudo apt-get install libssl-dev liblzo2-dev libpam0g-dev -y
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
# @brief Archive the build
#
# The dist function only takes care of the artifact. This function
# will also take care of all build logs. This will be mainly used for
# Jenkins.
#
function archive()
{
    if [ -z $1 ]; then
        echo "$USAGE" >&2
        exit 1
    fi

    mkdir -p $1
    mkdir -p $1/LOGS

    if [ -f $OBJ_DIR/$PACKAGE ]; then
        cp $OBJ_DIR/$PACKAGE $1
    else
        echo "ERROR: failed to locate strongswan pacakge. Did you build?"
        exit 1
    fi

    cp $OBJ_DIR/*.log $1/LOGS

}


#
# Based on arguments, decide what to do
#
case $1 in
    build)
        do_build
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
    archive)
        archive $2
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
