
#include "gmuos.h"

/*
 * GMU OS 0.1 - COMMAND CENTER
 * Educational C interface for MikeOS 4.7.0
 *
 * RESQ       - Emergency Response Center
 * COREWATCH  - System Information and Resource Monitor
 * TRACE      - Session Event Logger
 * SENTINEL   - System Service Diagnostics
 *
 * Runs in the existing 16-bit MikeOS environment.
 * No real hardware monitoring, virus scanning,
 * file-system recovery, or hardware repair is performed.
 */

#define BUFFER_SIZE 32
#define MAX_EVENTS 8
#define EVENT_LENGTH 32

#define CYAN     GMU_COLOR_CYAN
#define MAGENTA  GMU_COLOR_MAGENTA
#define GREEN    GMU_COLOR_GREEN
#define WHITE    GMU_COLOR_WHITE
#define YELLOW   GMU_COLOR_YELLOW

/* ---------------------------------------------------------
   GLOBAL DATA
   --------------------------------------------------------- */

static char time_buffer[BUFFER_SIZE];
static char date_buffer[BUFFER_SIZE];

/*
 * Global number buffer:
 * MikeOS display services receive a 16-bit memory offset.
 * Keeping the formatted number in static memory avoids
 * passing temporary stack-based character buffers.
 */
static char number_buffer[12];

static char event_log[MAX_EVENTS][EVENT_LENGTH];

static int event_count = 0;
static int total_events = 0;
static int session_active = 1;

/* ---------------------------------------------------------
   KEYBOARD INPUT
   --------------------------------------------------------- */

static int read_key(void)
{
    return (int)(gmu_wait_key() & 0x00FF);
}

/* ---------------------------------------------------------
   BASIC DISPLAY UTILITIES
   --------------------------------------------------------- */

static void print_line(const char *text)
{
    gmu_print(text);
    gmu_newline();
}

static void color_line(const char *text, gmu_u8 color)
{
    gmu_print_color(text, color);
    gmu_newline();
}

static void wait_return(void)
{
    print_line("");
    color_line("Press any key to return...", YELLOW);
    read_key();
}

/* ---------------------------------------------------------
   NUMBER DISPLAY
   --------------------------------------------------------- */

static void print_number(int number)
{
    int i;
    int j;
    char temp;

    if (number < 0)
    {
        gmu_print("-");
        number = -number;
    }

    if (number == 0)
    {
        gmu_print("0");
        gmu_newline();
        return;
    }

    i = 0;

    while (number > 0 && i < 10)
    {
        number_buffer[i] =
            (char)('0' + (number % 10));

        i++;
        number /= 10;
    }

    number_buffer[i] = '\0';

    /* Reverse the digits into normal display order. */
    for (j = 0; j < i / 2; j++)
    {
        temp = number_buffer[j];

        number_buffer[j] =
            number_buffer[i - 1 - j];

        number_buffer[i - 1 - j] = temp;
    }

    /* Print from static/global memory. */
    gmu_print(number_buffer);
    gmu_newline();
}

/* ---------------------------------------------------------
   TRACE - SESSION EVENT LOGGER
   --------------------------------------------------------- */

static void add_event(const char *event)
{
    int i;
    int j;

    if (event_count < MAX_EVENTS)
    {
        i = event_count;
        event_count++;
    }
    else
    {
        /* Remove the oldest event. */
        for (i = 0; i < MAX_EVENTS - 1; i++)
        {
            for (j = 0; j < EVENT_LENGTH; j++)
            {
                event_log[i][j] = event_log[i + 1][j];
            }
        }

        i = MAX_EVENTS - 1;
    }

    /* Copy the new event into the latest position. */
    for (j = 0;
         j < EVENT_LENGTH - 1 && event[j] != '\0';
         j++)
    {
        event_log[i][j] = event[j];
    }

    event_log[i][j] = '\0';

    total_events++;
}

static void show_trace(void)
{
    int i;

    gmu_clear();

    color_line("========================================", CYAN);
    color_line("       TRACE - DIGITAL INVESTIGATION", MAGENTA);
    color_line("========================================", CYAN);

    print_line("");
    color_line("SESSION EVENT TIMELINE", YELLOW);

    gmu_print("Events recorded: ");
    print_number(total_events);

    gmu_print("Events currently stored: ");
    print_number(event_count);

    print_line("");
    color_line("LATEST SESSION EVENTS", GREEN);

    if (event_count == 0)
    {
        print_line("No events recorded.");
    }
    else
    {
        for (i = 0; i < event_count; i++)
        {
            gmu_print(" > ");
            print_line(event_log[i]);
        }
    }

    print_line("");
    color_line("STORAGE INFORMATION", YELLOW);

    print_line("Temporary RAM session log");
    print_line("Only the latest 8 events are retained.");
    print_line("Events are not saved after exiting GMU OS.");

    print_line("");
    color_line("INVESTIGATION LIMITATIONS", YELLOW);

    print_line("No disk or file-system investigation is performed.");

    wait_return();
}

/* ---------------------------------------------------------
   RESQ - EMERGENCY RESPONSE CENTER
   --------------------------------------------------------- */

static void show_resq(void)
{
    int choice;

    while (1)
    {
        gmu_clear();

        color_line("========================================", CYAN);
        color_line("       RESQ - EMERGENCY RESPONSE", MAGENTA);
        color_line("========================================", CYAN);

        print_line("");
        color_line("1. Emergency contact information", GREEN);
        color_line("2. First-aid guidance", GREEN);
        color_line("3. Disaster preparedness", GREEN);
        color_line("4. Return to Command Center", YELLOW);

        print_line("");
        color_line("Select an option:", WHITE);

        choice = read_key();

        if (choice == '1')
        {
            gmu_clear();

            color_line("EMERGENCY CONTACT INFORMATION", MAGENTA);
            print_line("");

            color_line("112 - National Emergency Number", YELLOW);
            color_line("108 - Ambulance Emergency Service", YELLOW);

            print_line("");
            print_line("Call the appropriate emergency service");
            print_line("and clearly explain your location and");
            print_line("the nature of the emergency.");

            wait_return();
        }
        else if (choice == '2')
        {
            gmu_clear();

            color_line("FIRST-AID GUIDANCE", MAGENTA);
            print_line("");

            color_line("SEVERE BLEEDING", YELLOW);
            print_line("Apply firm, direct pressure with a clean");
            print_line("cloth or dressing and seek urgent help.");

            print_line("");
            color_line("BURNS", YELLOW);
            print_line("Cool the burn under cool running water");
            print_line("for 20 minutes. Do not apply ice.");

            print_line("");
            color_line("UNCONSCIOUS PERSON", YELLOW);
            print_line("Call emergency services. If not breathing");
            print_line("normally, begin CPR if trained.");

            print_line("");
            color_line("POSSIBLE SPINAL INJURY", YELLOW);
            print_line("Avoid moving the person unless there is");
            print_line("immediate danger.");

            wait_return();
        }
        else if (choice == '3')
        {
            gmu_clear();

            color_line("DISASTER PREPAREDNESS", MAGENTA);
            print_line("");

            print_line("1. Keep emergency contact details ready.");
            print_line("2. Prepare drinking water and basic supplies.");
            print_line("3. Keep a first-aid kit accessible.");
            print_line("4. Know your local evacuation routes.");
            print_line("5. Follow official emergency instructions.");

            wait_return();
        }
        else if (choice == '4')
        {
            return;
        }
    }
}

/* ---------------------------------------------------------
   COREWATCH - SYSTEM INFORMATION
   --------------------------------------------------------- */

static void show_corewatch(void)
{
    gmu_clear();

    color_line("========================================", CYAN);
    color_line("       COREWATCH - SYSTEM MONITOR", MAGENTA);
    color_line("========================================", CYAN);

    print_line("");

    color_line("SYSTEM INFORMATION", GREEN);

    print_line("Operating System : GMU OS 0.1");
    print_line("Base System      : MikeOS 4.7.0");
    print_line("Architecture     : x86");
    print_line("Execution Mode   : 16-bit real mode");
    print_line("Interface        : C-based application");

    print_line("");
    color_line("AVAILABLE SYSTEM SERVICES", GREEN);

    print_line("Keyboard input   : Application input active");
    print_line("Display service  : Application display active");

    gmu_get_time(time_buffer);
    gmu_get_date(date_buffer);

    print_line("");
    color_line("BIOS DATE AND TIME", GREEN);

    gmu_print("Date: ");
    print_line(date_buffer);

    gmu_print("Time: ");
    print_line(time_buffer);

    print_line("");
    color_line("RESOURCE MONITOR STATUS", YELLOW);

    print_line("CPU usage        : Not exposed by current kernel");
    print_line("Free RAM         : Not exposed by current kernel");
    print_line("Process list     : Not exposed by current kernel");

    print_line("");
    color_line("COREWATCH provides verified system information.", CYAN);

    wait_return();
}

/* ---------------------------------------------------------
   SENTINEL - SYSTEM DIAGNOSTICS
   --------------------------------------------------------- */

static void show_sentinel(void)
{
    int time_ok;
    int date_ok;

    gmu_clear();

    color_line("========================================", CYAN);
    color_line("    SENTINEL - SYSTEM INTELLIGENCE", MAGENTA);
    color_line("========================================", CYAN);

    print_line("");
    color_line("SYSTEM SERVICE DIAGNOSTICS", GREEN);

    print_line("");
    color_line("[OK] Application execution active", GREEN);
    color_line("[OK] Keyboard input service active", GREEN);
    color_line("[OK] Display output service active", GREEN);

    gmu_get_time(time_buffer);
    gmu_get_date(date_buffer);

    time_ok = (time_buffer[0] != '\0');
    date_ok = (date_buffer[0] != '\0');

    print_line("");

    if (time_ok)
    {
        color_line("[OK] BIOS time service responded", GREEN);
    }
    else
    {
        color_line("[CHECK] BIOS time response unavailable", YELLOW);
    }

    if (date_ok)
    {
        color_line("[OK] BIOS date service responded", GREEN);
    }
    else
    {
        color_line("[CHECK] BIOS date response unavailable", YELLOW);
    }

    print_line("");
    color_line("DIAGNOSTIC LIMITATIONS", YELLOW);

    print_line("These are basic software service checks.");
    print_line("This is not a complete hardware self-test.");
    print_line("No virus scan or file inspection is performed.");
    print_line("No automatic repair or recovery is performed.");

    print_line("");
    color_line("SENTINEL STATUS: BASIC CHECKS COMPLETED", CYAN);

    wait_return();
}

/* ---------------------------------------------------------
   SYSTEM INFORMATION
   --------------------------------------------------------- */

static void show_info(void)
{
    gmu_clear();

    color_line("========================================", CYAN);
    color_line("           ABOUT GMU OS", MAGENTA);
    color_line("========================================", CYAN);

    print_line("");

    color_line("GMU OS - COMMAND CENTER", GREEN);

    print_line("Version       : 0.1");
    print_line("Project       : Operating System Project");
    print_line("University    : GM University");
    print_line("Department    : Computer Science");
    print_line("Base OS       : MikeOS 4.7.0");
    print_line("Application   : C-oriented interface");

    print_line("");
    color_line("AVAILABLE MODULES", YELLOW);

    print_line("RESQ       - Emergency Response Center");
    print_line("COREWATCH  - System Resource Monitor");
    print_line("TRACE      - Digital Investigation Suite");
    print_line("SENTINEL   - System Diagnostics");

    print_line("");
    color_line("Designed for operating system learning.", CYAN);

    wait_return();
}

/* ---------------------------------------------------------
   COMMAND TERMINAL
   --------------------------------------------------------- */

static void show_terminal(void)
{
    int choice;

    while (1)
    {
        gmu_clear();

        color_line("========================================", CYAN);
        color_line("          GMU COMMAND TERMINAL", MAGENTA);
        color_line("========================================", CYAN);

        print_line("");
        print_line("1. RESQ");
        print_line("2. COREWATCH");
        print_line("3. TRACE");
        print_line("4. SENTINEL");
        print_line("5. SYSTEM INFORMATION");
        print_line("6. HELP");
        print_line("7. RETURN");

        print_line("");
        color_line("Select command:", YELLOW);

        choice = read_key();

        if (choice == '1')
        {
            add_event("Terminal: RESQ opened");
            show_resq();
        }
        else if (choice == '2')
        {
            add_event("Terminal: COREWATCH opened");
            show_corewatch();
        }
        else if (choice == '3')
        {
            add_event("Terminal: TRACE opened");
            show_trace();
        }
        else if (choice == '4')
        {
            add_event("Terminal: SENTINEL opened");
            show_sentinel();
        }
        else if (choice == '5')
        {
            show_info();
        }
        else if (choice == '6')
        {
            gmu_clear();

            color_line("TERMINAL HELP", MAGENTA);
            print_line("");

            print_line("Use number keys to open modules.");
            print_line("Use option 7 to return to the dashboard.");

            wait_return();
        }
        else if (choice == '7')
        {
            return;
        }
    }
}

/* ---------------------------------------------------------
   MAIN COMMAND CENTER DASHBOARD
   --------------------------------------------------------- */

static void show_dashboard(void)
{
    int choice;

    while (session_active)
    {
        gmu_clear();

        color_line("========================================", CYAN);
        color_line("         GMU OS - COMMAND CENTER", MAGENTA);
        color_line("========================================", CYAN);

        print_line("");

        gmu_get_time(time_buffer);
        gmu_get_date(date_buffer);

        gmu_print("DATE: ");
        print_line(date_buffer);

        gmu_print("TIME: ");
        print_line(time_buffer);

        print_line("");

        color_line("SELECT OPERATIONAL MODULE", YELLOW);

        print_line("");
        color_line("[1] RESQ       - Emergency Response", GREEN);
        color_line("[2] COREWATCH  - System Monitor", CYAN);
        color_line("[3] TRACE      - Digital Investigation", MAGENTA);
        color_line("[4] SENTINEL   - System Diagnostics", YELLOW);

        print_line("");
        color_line("[5] COMMAND TERMINAL", WHITE);
        color_line("[6] SYSTEM INFORMATION", WHITE);
        color_line("[7] EXIT GMU OS APPLICATION", YELLOW);

        print_line("");
        color_line("========================================", CYAN);
        color_line("GMU OS 0.1 | COMMAND CENTER ONLINE", GREEN);
        color_line("========================================", CYAN);

        print_line("");
        color_line("Enter your selection:", WHITE);

        choice = read_key();

        if (choice == '1')
        {
            add_event("RESQ module opened");
            show_resq();
        }
        else if (choice == '2')
        {
            add_event("COREWATCH module opened");
            show_corewatch();
        }
        else if (choice == '3')
        {
            add_event("TRACE module opened");
            show_trace();
        }
        else if (choice == '4')
        {
            add_event("SENTINEL module opened");
            show_sentinel();
        }
        else if (choice == '5')
        {
            add_event("Command terminal opened");
            show_terminal();
        }
        else if (choice == '6')
        {
            add_event("System information viewed");
            show_info();
        }
        else if (choice == '7')
        {
            add_event("Command Center exited");

            gmu_clear();

            color_line("========================================", CYAN);
            color_line("       GMU OS - SESSION TERMINATED", MAGENTA);
            color_line("========================================", CYAN);

            print_line("");
            color_line("Thank you for using GMU OS.", GREEN);

            session_active = 0;
        }
    }
}

/* ---------------------------------------------------------
   APPLICATION ENTRY POINT
   --------------------------------------------------------- */

void main_function(void)
{
    add_event("GMU OS Command Center started");

    show_dashboard();
}

GMU_C_ENTRY(main_function)
