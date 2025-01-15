/*
 * auth-script OpenVPN plugin
 * 
 * Runs an external script to decide whether to authenticate a user or not.
 * Useful for checking 2FA on VPN auth attempts as it doesn't block the main
 * openvpn process, unlike passing the script to --auth-user-pass-verify.
 * 
 * Functions required to be a valid OpenVPN plugin:
 * openvpn_plugin_open_v3
 * openvpn_plugin_func_v3
 * openvpn_plugin_close_v1
 */

/* Required to use strdup */
//#define __EXTENSIONS__

/********** Includes */
#include <stddef.h>
#include <errno.h>
#include <openvpn-plugin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <stdbool.h>

/********** Constants */
/* For consistency in log messages */
#define PLUGIN_NAME "alk-plugin"
#define OPENVPN_PLUGIN_VERSION_MIN 3
#define SCRIPT_NAME_IDX 0

/* Where we store our own settings/state */
struct plugin_context
{
    plugin_log_t plugin_log;
    const char *argv[];
};

/* Handle an authentication request */
static int deferred_handler(struct plugin_context *context,
                            const char *argv[],
                            const char *envp[])
{
    plugin_log_t log = context->plugin_log;
    int pid;

    log(PLOG_NOTE, PLUGIN_NAME,
        "Deferred handler using script_path=%s",
        context->argv[SCRIPT_NAME_IDX]);

    pid = fork();

    /* Parent - child failed to fork */
    if (pid < 0)
    {
        log(PLOG_ERR, PLUGIN_NAME,
            "pid failed < 0 check, got %d", pid);
        return OPENVPN_PLUGIN_FUNC_ERROR;
    }

    /* Parent - child forked successfully 
     *
     * Here we wait until that child completes before notifying OpenVPN of
     * our status.
     */
    if (pid == 0)
    {
        log(PLOG_NOTE, PLUGIN_NAME, "child process %ld", (long)getpid());
    }

    if (pid > 0)
    {
        int wait_rc;
        int wstatus;

        log(PLOG_NOTE, PLUGIN_NAME, "child pid is %d", pid);

        /* Block until the child returns */
        wait_rc = waitpid(pid, &wstatus, 0);

        /* Values less than 0 indicate no child existed */
        if (wait_rc < 0)
        {
            log(PLOG_ERR, PLUGIN_NAME,
                "wait failed for pid %d, waitpid got %d",
                pid, wait_rc);
            return OPENVPN_PLUGIN_FUNC_ERROR;
        }

        /* WIFEXITED will be true if the child exited normally, any
         * other return indicates an abnormal termination.
         */
        if (WIFEXITED(wstatus))
        {
            log(PLOG_NOTE, PLUGIN_NAME,
                "child pid %d exited with status %d",
                pid, WEXITSTATUS(wstatus));
            return WEXITSTATUS(wstatus);
        }

        log(PLOG_ERR, PLUGIN_NAME,
            "child pid %d terminated abnormally",
            pid);
        return OPENVPN_PLUGIN_FUNC_ERROR;
    }

    log(PLOG_NOTE, PLUGIN_NAME, "process %ld", (long)getpid());
    /* Child Control - Spin off our sucessor */
    pid = fork();

    /* Notify our parent that our child faild to fork */
    if (pid < 0)
        exit(OPENVPN_PLUGIN_FUNC_ERROR);

    /* Let our parent know that our child is working appropriately */
    if (pid > 0)
    {
        log(PLOG_NOTE, PLUGIN_NAME, "process %ld", (long)getpid());
        exit(OPENVPN_PLUGIN_FUNC_DEFERRED);
    }
    /* Child Spawn - This process actually spawns the script */

    log(PLOG_NOTE, PLUGIN_NAME, "finally process %ld", (long)getpid());
    /* Daemonize */
    umask(0);
    setsid();

    /* Close open files and move to root */
    int chdir_rc = chdir("/");
    if (chdir_rc < 0)
        log(PLOG_NOTE, PLUGIN_NAME, "Error trying to change pwd to \'/\'");
/*
    close(STDIN_FILENO);
    close(STDOUT_FILENO);
    close(STDERR_FILENO);
*/
    int execve_rc = execve(context->argv[0],
                           (char *const *)argv,
                           (char *const *)envp);
    if (execve_rc == -1)
    {
        switch (errno)
        {
        case E2BIG:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: E2BIG");
            break;
        case EACCES:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: EACCES");
            break;
        case EAGAIN:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: EAGAIN");
            break;
        case EFAULT:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: EFAULT");
            break;
        case EINTR:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: EINTR");
            break;
        case EINVAL:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: EINVAL");
            break;
        case ELOOP:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: ELOOP");
            break;
        case ENAMETOOLONG:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: ENAMETOOLONG");
            break;
        case ENOENT:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: ENOENT");
            break;
        case ENOEXEC:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: ENOEXEC");
            break;
        case ENOLINK:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: ENOLINK");
            break;
        case ENOMEM:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: ENOMEM");
            break;
        case ENOTDIR:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: ENOTDIR");
            break;
        case ETXTBSY:
            log(PLOG_NOTE, PLUGIN_NAME,
                "Error trying to exec: ETXTBSY");
            break;
        default:
            log(PLOG_ERR, PLUGIN_NAME,
                "Error trying to exec: unknown, errno: %d",
                errno);
        }
    }
    exit(EXIT_FAILURE);
}

static const char *
get_env(const char *name, const char *envp[])
{
    if (envp)
    {
        int i;
        const int namelen = strlen(name);
        for (i = 0; envp[i]; ++i)
        {
            if (!strncmp(envp[i], name, namelen))
            {
                const char *cp = envp[i] + namelen;
                if (*cp == '=')
                {
                    return cp + 1;
                }
            }
        }
    }
    return NULL;
}

/* Handle an authentication request */
static int assign_ip_address(struct plugin_context *context,
                             const char *envp[],
                             struct openvpn_plugin_args_func_return *retptr)
{
    FILE *pFile = NULL;
    plugin_log_t log = context->plugin_log;
    int bufferLength = 255;
    char buffer[bufferLength];
    char segment_ip[bufferLength];

    /* get username from envp string array */
    const char *username = get_env("username", envp);
    const char *auth_control_file = get_env("auth_control_file", envp);
    struct openvpn_plugin_string_list **retList = retptr->return_list;
    int line_num = 1;
    bool has_customer_ip = false;

    pFile = fopen(auth_control_file, "r");
    if (pFile != NULL)
    {
        while (fgets(buffer, bufferLength, pFile))
        {
            buffer[strcspn(buffer, "\n")] = '\0';

            // The 2nd line of the auth_control_file has the ip address.
            if (line_num == 2) {
                strncpy(segment_ip, buffer, bufferLength);
            }

            if (line_num == 3) {
                has_customer_ip = true;
                break;
            }

            line_num++;
        }
        // buffer now has the IP address to be assigned to the client

        struct openvpn_plugin_string_list *config = calloc(1, sizeof(struct openvpn_plugin_string_list));
        if (!*retList)
            *retList = config;
        else
            (*retList)->next = config;
        char ip_string[bufferLength];
        config->name = calloc(1, strlen("config")+1);
        strcpy(config->name, "config");
        if (has_customer_ip) {
            // sprintf(ip_string, "ifconfig-push %s %s\npush \"setenv-safe CUSTOMER_IP %s\"", segment_ip, "255.255.0.0", buffer);
            sprintf(ip_string, "ifconfig-push %s %s\npush \"client-ip %s\"", segment_ip, "255.255.0.0", buffer);
        } else {
            sprintf(ip_string, "ifconfig-push %s %s", segment_ip, "255.255.0.0");
        }
        config->value = calloc(1, strlen(ip_string)+1);
        strncpy(config->value, ip_string, strlen(ip_string));
        config->value[strlen(ip_string)] = '\0';

        log(PLOG_NOTE, PLUGIN_NAME, 
            "username = %s, config_key,value=%s:%s, ip = %s",
            username, config->name, config->value, segment_ip);
        fclose(pFile);
        return OPENVPN_PLUGIN_FUNC_SUCCESS;
    }
    else
    {
        // LOG and return Failure
        log(PLOG_NOTE, PLUGIN_NAME, "Failed to open file : %s\n", auth_control_file);
        return OPENVPN_PLUGIN_FUNC_ERROR;
    }
}

/* We require OpenVPN Plugin API v3 */
OPENVPN_EXPORT int openvpn_plugin_min_version_required_v1()
{
    return OPENVPN_PLUGIN_VERSION_MIN;
}

/* 
 * Handle plugin initialization
 *        arguments->argv[0] is path to shared lib
 *        arguments->argv[1] is expected to be path to script
 */
OPENVPN_EXPORT int openvpn_plugin_open_v3(const int struct_version,
                                          struct openvpn_plugin_args_open_in const *arguments,
                                          struct openvpn_plugin_args_open_return *retptr)
{
    plugin_log_t log = arguments->callbacks->plugin_log;

    struct plugin_context *context = NULL;

    log(PLOG_ERR, PLUGIN_NAME, "openvpn_plugin_open_v3 with struct_version %d", struct_version);
    /* Safeguard on openvpn versions */
    if (struct_version < OPENVPN_PLUGINv3_STRUCTVER)
    {
        log(PLOG_ERR, PLUGIN_NAME, "ERROR: struct version newer than required %d", OPENVPN_PLUGINv3_STRUCTVER);
        return OPENVPN_PLUGIN_FUNC_ERROR;
    }

    /* Tell OpenVPN we want to handle these calls */
    retptr->type_mask =
        OPENVPN_PLUGIN_MASK(OPENVPN_PLUGIN_AUTH_USER_PASS_VERIFY)
        |OPENVPN_PLUGIN_MASK(OPENVPN_PLUGIN_CLIENT_CONNECT_V2);
        //|OPENVPN_PLUGIN_MASK(OPENVPN_PLUGIN_LEARN_ADDRESS);


    /*
     * Determine the size of the arguments provided so we can allocate and
     * argv array of appropriate length.
     */
    size_t arg_size = 0;
    for (int arg_idx = 1; arguments->argv[arg_idx]; arg_idx++)
        arg_size += strlen(arguments->argv[arg_idx]);

    log(PLOG_ERR, PLUGIN_NAME, "openvpn_plugin_open_v3 arg_size %d", (int)arg_size);
    /* 
     * Plugin init will fail unless we create a handler, so we'll store our
     * script path and it's arguments there as we have to create it anyway. 
     */
    context = (struct plugin_context *)malloc(
        sizeof(struct plugin_context) + arg_size);
    memset(context, 0, sizeof(struct plugin_context) + arg_size);
    context->plugin_log = log;

    /* 
     * Check we've been handed a script path to call
     * This comes directly from openvpn config file:
     *           plugin /path/to/auth.so /path/to/auth/script.sh
     *
     * IDX 0 should correspond to the library, IDX 1 should be the
     * script, and any subsequent entries should be arguments to the script.
     *
     * Note that if arg_size is 0 no script argument was included.
     */
    if (arg_size > 0)
    {
        memcpy(&context->argv, &arguments->argv[1], arg_size);

        log(PLOG_NOTE, PLUGIN_NAME,
            "script_path=%s",
            context->argv[SCRIPT_NAME_IDX]);
    }
    else
    {
        free(context);
        log(PLOG_ERR, PLUGIN_NAME,
            "ERROR: no script_path specified in config file");
        return OPENVPN_PLUGIN_FUNC_ERROR;
    }

    /* Pass state back to OpenVPN so we get handed it back later */
    retptr->handle = (openvpn_plugin_handle_t)context;

    log(PLOG_NOTE, PLUGIN_NAME, "plugin initialized successfully");

    return OPENVPN_PLUGIN_FUNC_SUCCESS;
}

/* Called when we need to handle OPENVPN_PLUGIN_AUTH_USER_PASS_VERIFY calls */
OPENVPN_EXPORT int openvpn_plugin_func_v3(const int struct_version,
                                          struct openvpn_plugin_args_func_in const *arguments,
                                          struct openvpn_plugin_args_func_return *retptr)
{
    (void)retptr; /* Squish -Wunused-parameter warning */
    struct plugin_context *context =
        (struct plugin_context *)arguments->handle;
    plugin_log_t log = context->plugin_log;

    log(PLOG_NOTE, PLUGIN_NAME, "FUNC: openvpn_plugin_func_v3");

    /* Safeguard on openvpn versions */
    if (struct_version < OPENVPN_PLUGINv3_STRUCTVER)
    {
        log(PLOG_ERR, PLUGIN_NAME,
            "ERROR: struct version was older than required");
        return OPENVPN_PLUGIN_FUNC_ERROR;
    }

    if (arguments->type == OPENVPN_PLUGIN_AUTH_USER_PASS_VERIFY)
    {
        log(PLOG_NOTE, PLUGIN_NAME,
            "Handling auth with deferred script");
        return deferred_handler(context, arguments->argv, arguments->envp);
    }
    else if (arguments->type == OPENVPN_PLUGIN_CLIENT_CONNECT_V2)
    {
        log(PLOG_NOTE, PLUGIN_NAME,
            "Handling CLIENT_CONNECT_V2");
        return assign_ip_address(context, arguments->envp, retptr);
    }
    else if (arguments->type == OPENVPN_PLUGIN_LEARN_ADDRESS)
    {
        log(PLOG_NOTE, PLUGIN_NAME,
            "Handling learn address with deferred script");
        (void)deferred_handler(context, arguments->argv, arguments->envp);
        return OPENVPN_PLUGIN_FUNC_SUCCESS;
    }
    else
        return OPENVPN_PLUGIN_FUNC_SUCCESS;
}

OPENVPN_EXPORT void openvpn_plugin_close_v1(openvpn_plugin_handle_t handle)
{
    struct plugin_context *context = (struct plugin_context *)handle;
    free(context);
}
