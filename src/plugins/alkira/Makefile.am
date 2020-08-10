#
# OpenVPN (TM) Alkira Plugin -- OpenVPN Plugin
#
# Copyright (C) 2020 Alkira Inc. All Rights Reserved.
#
MAINTAINERCLEANFILES = \
	$(srcdir)/Makefile.in

AM_CFLAGS = -g \
	-I$(top_srcdir)/include \
	$(PLUGIN_ALKIRA_CFLAGS) \
	$(OPTIONAL_CRYPTO_CFLAGS)

plugin_LTLIBRARIES = openvpn-plugin-alkira.la
dist_doc_DATA = README.alkira

openvpn_plugin_alkira_la_SOURCES = \
	openvpn-alk-plugin.c \
	bitstring.h \
	openvpn-alk-plugin.exports
openvpn_plugin_alkira_la_LIBADD = \
	$(PLUGIN_ALKIRA_LIBS)
openvpn_plugin_alkira_la_LDFLAGS = $(AM_LDFLAGS) \
	-export-symbols "$(srcdir)/alkira.exports" \
	-module -shared -avoid-version -no-undefined
