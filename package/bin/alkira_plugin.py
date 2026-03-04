#!/usr/bin/python3

import sys
import os
import json
import requests

CMD_TIMEOUT = 60


def write_auth_control_file(control_status, ip_address="", customer_ip=""):
    auth_control_file = os.environ.get('auth_control_file', None)
    if auth_control_file:
        f = open(auth_control_file, 'w')
        f.write(control_status)
        if ip_address != "":
            f.write(ip_address + "\n")
        if customer_ip != "":
            f.write(customer_ip)
        f.close()


def auth_user_pass_verify_plugin_call():
    cn = os.environ.get("X509_0_CN").split('=')
    tenant_network_id = cn[0].split("-")[-1]
    connector_name = os.environ.get("connector_name")
    #template_name_in_cert = cn[-2]
    username = os.environ.get("username")
    password = os.environ.get("password")
    common_name = os.environ.get("common_name")
    untrusted_ip = os.environ.get("untrusted_ip")
    untrusted_port = os.environ.get("untrusted_port")
    platform = os.environ.get("IV_PLAT")
    proto = os.environ.get("proto_1")
    if proto == "tcp-server":
        proto = "tcp"
    print("username {}, t_nt_id {}, cn {}, connector_name {}, proto {}".format(username, tenant_network_id, cn[0], connector_name, proto))

    reqUri = "http://localhost:7220/remote-vpn/userAuthenticate"
    content = {
        'tenant_network_id': int(tenant_network_id),
        'connector_name': connector_name,
        'username': username,
        'password': password,
        'common_name': common_name,
        'remote_ip_port': untrusted_ip+":"+untrusted_port,
        'platform': platform,
        'proto': proto
    }
    response = requests.post(reqUri, json=content, timeout=CMD_TIMEOUT)
    #print(response)
    if response.status_code == 200:
        print("Successfully authenticated user:{} IP.port:{}:{} for tenant:{}, connector:{}\n".format(username, untrusted_ip, untrusted_port, tenant_network_id, connector_name))
        # write ip address to assign as part of the client_connect_v2 to the auth_control file
        res = response.json()
        write_auth_control_file("1\n", res.get("ip_address"), res.get("customer_ip", ""))
        return True
    else:
        sys.stderr.write("Failed to authenticate user:{} for tenant:{}, connector:{}\n".format(username, tenant_network_id, connector_name))
        return False


def learn_address_plugin_call(is_add, assignedIP):
    cn = os.environ.get("X509_0_CN").split('=')
    tenant_network_id = cn[0].split("_")[-1]
    connector_name = os.environ.get("connector_name")
    #template_name_in_cert = cn[-2]
    username = os.environ.get("username")
    print("username {}, t_nt_id {}, cn {}, connector_name {} is_add {} assignedIP {}".format(username, tenant_network_id, cn[0], connector_name, is_add, assignedIP))

    reqUri = "http://localhost:7220/remote-vpn/learnClientAddr"
    content = {
        'tenant_network_id': int(tenant_network_id),
        'connector_name': connector_name,
        'username': username,
        'assigned_ip': assignedIP,
        'is_add': is_add
    }
    response = requests.post(reqUri, json=content, timeout=CMD_TIMEOUT)
    if response.status_code == 200:
        print("Successfully added user:{} for tenant:{}, connector:{}\n".format(username, tenant_network_id, connector_name))
        write_auth_control_file("1")
        return True
    else:
        print("Failed learn_address iptables:{} for tenant:{}, connector:{}\n".format(username, tenant_network_id, connector_name))
        return False


def main():
    #print("In main function, argv len ", len(sys.argv))
    if len(sys.argv) == 1:
        # called as script without args
        return auth_user_pass_verify_plugin_call()
    elif len(sys.argv) >= 2:
        # called as script with args -
        assignedIP = sys.argv[2]
        operation = sys.argv[1]
        #print("In main function, argv len  argv ", len(sys.argv), sys.argv)
        return learn_address_plugin_call(operation == 'add', assignedIP)


if __name__ == "__main__":
    #print("Invoked the plugin")
    if main():
        sys.exit(0)
    write_auth_control_file("0")
    sys.exit(1)
