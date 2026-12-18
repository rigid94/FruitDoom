//
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//     OPL software emulation for the phone.
//
// FruitDoom: Chocolate Doom's opl_sdl.c without SDL. The chip and its callbacks run inside fd_opl_render, which the
// app's sound pump calls; one lock (port/mixer.c) keeps them apart from the engine thread.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "opl3.h"
#include "opl.h"
#include "opl_internal.h"
#include "opl_queue.h"
#include "../port/fd.h"

typedef struct
{
    unsigned int rate;        // Number of times the timer is advanced per sec.
    unsigned int enabled;     // Non-zero if timer is enabled.
    unsigned int value;       // Last value that was set.
    uint64_t expire_time;     // Calculated time that timer will expire.
} opl_timer_t;

static opl_callback_queue_t *callback_queue;   // NULL: no music
static uint64_t current_time;                  // us
static int opl_paused;
static uint64_t pause_offset;                  // us spent paused
static opl3_chip opl_chip;
static int opl_opl3mode;
static int register_num = 0;
static opl_timer_t timer1 = { 12500, 0, 0, 0 };
static opl_timer_t timer2 = { 3125, 0, 0, 0 };

// Advance time, invoking any callback functions as appropriate.

static void AdvanceUs(uint64_t us)
{
    opl_callback_t callback;
    void *callback_data;

    current_time += us;

    if (opl_paused)
    {
        pause_offset += us;
    }

    while (!OPL_Queue_IsEmpty(callback_queue)
        && current_time >= OPL_Queue_Peek(callback_queue) + pause_offset)
    {
        if (!OPL_Queue_Pop(callback_queue, &callback, &callback_data))
        {
            break;
        }

        callback(callback_data);
    }
}

void opl_phone_skip(uint64_t us)
{
    fd_sound_lock();
    if (callback_queue != NULL)
    {
        AdvanceUs(us);
    }
    fd_sound_unlock();
}

void fd_opl_render(int16_t *out, int n)
{
    static uint64_t rest;   // of a microsecond, so the music keeps time

    fd_sound_lock();

    if (callback_queue == NULL)
    {
        memset(out, 0, (size_t) n * 4);
        fd_sound_unlock();
        return;
    }

    while (n > 0)
    {
        uint64_t nsamples = (uint64_t) n;

        if (!opl_paused && !OPL_Queue_IsEmpty(callback_queue))
        {
            uint64_t next = OPL_Queue_Peek(callback_queue) + pause_offset;

            nsamples = next > current_time
                     ? ((next - current_time) * opl_sample_rate + OPL_SECOND - 1) / OPL_SECOND
                     : 1;

            if (nsamples > (uint64_t) n)
            {
                nsamples = (uint64_t) n;
            }
        }

        OPL3_GenerateStream(&opl_chip, out, (uint32_t) nsamples);
        out += nsamples * 2;
        n -= (int) nsamples;

        rest += nsamples * OPL_SECOND;
        AdvanceUs(rest / opl_sample_rate);
        rest %= opl_sample_rate;
    }

    fd_sound_unlock();
}

static void OPL_Phone_Shutdown(void)
{
    fd_sound_lock();
    if (callback_queue != NULL)
    {
        OPL_Queue_Destroy(callback_queue);
        callback_queue = NULL;
    }
    fd_sound_unlock();
}

static int OPL_Phone_Init(unsigned int port_base)
{
    (void) port_base;
    fd_sound_lock();
    opl_paused = 0;
    pause_offset = 0;
    current_time = 0;
    OPL3_Reset(&opl_chip, opl_sample_rate);
    opl_opl3mode = 0;
    callback_queue = OPL_Queue_Create();
    fd_sound_unlock();

    return 1;
}

static unsigned int OPL_Phone_PortRead(opl_port_t port)
{
    unsigned int result = 0;

    if (port == OPL_REGISTER_PORT_OPL3)
    {
        return 0xff;
    }

    if (timer1.enabled && current_time > timer1.expire_time)
    {
        result |= 0x80;   // Either have expired
        result |= 0x40;   // Timer 1 has expired
    }

    if (timer2.enabled && current_time > timer2.expire_time)
    {
        result |= 0x80;   // Either have expired
        result |= 0x20;   // Timer 2 has expired
    }

    return result;
}

static void OPLTimer_CalculateEndTime(opl_timer_t *timer)
{
    int tics;

    if (timer->enabled)
    {
        tics = 0x100 - timer->value;
        timer->expire_time = current_time
                           + ((uint64_t) tics * OPL_SECOND) / timer->rate;
    }
}

static void WriteRegister(unsigned int reg_num, unsigned int value)
{
    switch (reg_num)
    {
        case OPL_REG_TIMER1:
            timer1.value = value;
            OPLTimer_CalculateEndTime(&timer1);
            break;

        case OPL_REG_TIMER2:
            timer2.value = value;
            OPLTimer_CalculateEndTime(&timer2);
            break;

        case OPL_REG_TIMER_CTRL:
            if (value & 0x80)
            {
                timer1.enabled = 0;
                timer2.enabled = 0;
            }
            else
            {
                if ((value & 0x40) == 0)
                {
                    timer1.enabled = (value & 0x01) != 0;
                    OPLTimer_CalculateEndTime(&timer1);
                }

                if ((value & 0x20) == 0)
                {
                    timer2.enabled = (value & 0x02) != 0;
                    OPLTimer_CalculateEndTime(&timer2);
                }
            }

            break;

        case OPL_REG_NEW:
            opl_opl3mode = value & 0x01;
            // fall through

        default:
            OPL3_WriteRegBuffered(&opl_chip, reg_num, value);
            break;
    }
}

static void OPL_Phone_PortWrite(opl_port_t port, unsigned int value)
{
    fd_sound_lock();
    if (port == OPL_REGISTER_PORT)
    {
        register_num = value;
    }
    else if (port == OPL_REGISTER_PORT_OPL3)
    {
        register_num = value | 0x100;
    }
    else if (port == OPL_DATA_PORT)
    {
        WriteRegister(register_num, value);
    }
    fd_sound_unlock();
}

static void OPL_Phone_SetCallback(uint64_t us, opl_callback_t callback, void *data)
{
    fd_sound_lock();
    OPL_Queue_Push(callback_queue, callback, data, current_time - pause_offset + us);
    fd_sound_unlock();
}

static void OPL_Phone_ClearCallbacks(void)
{
    fd_sound_lock();
    OPL_Queue_Clear(callback_queue);
    fd_sound_unlock();
}

static void OPL_Phone_SetPaused(int paused)
{
    fd_sound_lock();
    opl_paused = paused;
    fd_sound_unlock();
}

static void OPL_Phone_AdjustCallbacks(float factor)
{
    fd_sound_lock();
    OPL_Queue_AdjustCallbacks(callback_queue, current_time - pause_offset, factor);
    fd_sound_unlock();
}

opl_driver_t opl_phone_driver =
{
    "Phone",
    OPL_Phone_Init,
    OPL_Phone_Shutdown,
    OPL_Phone_PortRead,
    OPL_Phone_PortWrite,
    OPL_Phone_SetCallback,
    OPL_Phone_ClearCallbacks,
    fd_sound_lock,
    fd_sound_unlock,
    OPL_Phone_SetPaused,
    OPL_Phone_AdjustCallbacks,
};
