#define TEST_SUITE "dcimgui"
#include "test.h"

#include <dcimgui/dcimgui.h>
#include <dcimgui/dcimgui_internal.h>

#if PLAT_OS != PLAT_OS_WINDOWS
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#if PLAT_OS == PLAT_OS_LINUX
#include <sys/prctl.h>
#endif

// Runs func in a child with stdout in output, returns its wait status
static int dcimgui_in_child(void (*func)(), char* output, size_t size) {
    int fds[2];
    if(pipe(fds) != 0) {
        return -1;
    }
    fflush(stdout);
    const pid_t pid = fork();
    if(pid < 0) {
        return -1;
    }
    if(pid == 0) {
#if PLAT_OS == PLAT_OS_LINUX
        // No core dump when crashing on purpose
        prctl(PR_SET_DUMPABLE, 0);
#endif
        dup2(fds[1], STDOUT_FILENO);
        plat_log_set_level(PLAT_LOG_LEVEL_TRACE);
        func();
        fflush(stdout);
        _exit(0);
    }
    close(fds[1]);

    // Keeps draining when full, a child blocked on a full pipe never exits
    size_t len = 0;
    char discard[256];
    ssize_t res;
    do {
        if(len < size - 1) {
            res = read(fds[0], &output[len], size - 1 - len);
            len += res > 0 ? res : 0;
        } else {
            res = read(fds[0], discard, sizeof(discard));
        }
    } while(res > 0);
    output[len] = '\0';
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    return status;
}

// Whether a single line of output has all of the parts
static bool dcimgui_line_has(const char* output, const char* a, const char* b) {
    for(const char* line = output; line != NULL && *line != '\0';) {
        const char* end = strchr(line, '\n');
        const size_t line_len = end != NULL ? (size_t)(end - line) : strlen(line);
        char buf[512];
        snprintf(buf, sizeof(buf), "%.*s", (int)MIN(line_len, sizeof(buf) - 1), line);
        if(strstr(buf, a) != NULL && strstr(buf, b) != NULL) {
            return true;
        }
        line = end != NULL ? end + 1 : NULL;
    }
    return false;
}

static void dcimgui_log_lines() {
    ImGui_CreateContext(NULL);
    ImGui_DebugLog("plain line\n");
    ImGui_DebugLog("[imgui-error] broken thing\n");
    ImGui_DebugLog("[focus] moved\n");
    ImGui_DestroyContext(NULL);
}

TEST(log) {
    char output[4096];
    const int status = dcimgui_in_child(dcimgui_log_lines, output, sizeof(output));
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(dcimgui_line_has(output, "[D][ImGui]", "plain line"));
    CHECK(dcimgui_line_has(output, "[E][ImGui]", "broken thing"));
    CHECK(dcimgui_line_has(output, "[D][ImGui]", "[focus] moved"));
    // Frame count, error kind and newlines are left out
    CHECK(strstr(output, "[00000]") == NULL);
    CHECK(strstr(output, "[imgui-error]") == NULL);
    CHECK(strstr(output, "plain line\n\n") == NULL);
}

// Prints what the crash popup would show, marked so it can be told apart from the log
static void dcimgui_crash_handler(const char* message) {
    printf("handler: %s\n", message);
}

static void dcimgui_missing_end() {
    plat_crash_set_handler(dcimgui_crash_handler);
    ImGui_CreateContext(NULL);
    ImGuiIO* io = ImGui_GetIO();
    io->IniFilename = NULL;
    io->DisplaySize = (ImVec2){640.0f, 480.0f};
    io->DeltaTime = 1.0f / 60.0f;
    io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ImGui_NewFrame();
    ImGui_Begin("Unended", NULL, ImGuiWindowFlags_None);
    ImGui_EndFrame();
}

// Recoverable errors crash in release builds too, with the message and where imgui found it
TEST(user_error) {
    char output[4096];
    const int status = dcimgui_in_child(dcimgui_missing_end, output, sizeof(output));
    CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGTRAP);
    CHECK(dcimgui_line_has(output, "[E][ImGui]", "In window 'Unended': Missing End()"));
    CHECK(dcimgui_line_has(output, "imgui.cpp:", "in ErrorRecoveryTryToRecoverState():"));
    CHECK(dcimgui_line_has(output, "[E][Crash]", "IM_ASSERT((0) && \"Missing End()\")"));
    // With the error line naming the window, for the crash popup which only gets the crash lines
    const char* error = "In window 'Unended': Missing End()";
    CHECK(dcimgui_line_has(output, "[E][Crash]", error));
    const char* handled = strstr(output, "handler: ");
    CHECK(handled != NULL && strstr(handled, error) != NULL);
}

#ifndef NDEBUG
static void dcimgui_assert_no_context() {
    // An earlier error isn't about this assert
    ImGui_CreateContext(NULL);
    ImGui_DebugLog("[imgui-error] In window 'Earlier': Missing End()\n");
    ImGui_DestroyContext(NULL);
    ImGui_SetCurrentContext(NULL);
    ImGui_GetStyle();
}

// Crash with our message and box instead of a plain assert() abort
TEST(assert) {
    char output[4096];
    const int status = dcimgui_in_child(dcimgui_assert_no_context, output, sizeof(output));
    CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGTRAP);
    CHECK(
        dcimgui_line_has(output, "[E][Crash]", "IM_ASSERT(GImGui != NULL && \"No current context"));
    CHECK(dcimgui_line_has(output, "imgui.cpp:", "in GetStyle()"));
    CHECK(!dcimgui_line_has(output, "[E][Crash]", "Earlier"));
}
#endif
#endif
