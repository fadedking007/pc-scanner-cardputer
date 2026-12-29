// Made by getkeys.py from the Flipper app.
static void send_job(Pc* p) {
    p->job = JobSending;
    p->job_id = 1 + furi_hal_random_get() % 60000;
    p->job_frame = p->frame;
}

// Returns false when it's time to leave
static bool handle_key(Pc* p, const InputEvent* e) {
    if(saver_key(p, e->type == InputTypePress, e->type == InputTypeRelease)) return true;
    p->touched = p->frame;
    if(p->update.state != UpdateOff) {
        if(e->type == InputTypeShort && e->key == InputKeyBack &&
           p->update.state == UpdateReceiving) {
            update_io_cancel(p->io);
            p->update.state = UpdateFailed;
        }
        return true;
    }
    if(p->low_show && !pc_playing(p)) {
        if(e->type == InputTypeShort) p->low_show = false;
        return true;
    }
    if(p->live && p->booting) { // any button skips it
        if(e->type == InputTypeShort) pc_boot_end(p);
        return true;
    }
    if(p->live && p->warn && p->set[SetMessage] && p->job == JobIdle && !pc_playing(p)) {
        if(e->type == InputTypeShort) {
            p->warn = 0;
            p->testing = false;
        }
        return true;
    }
    if(p->job == JobConfirm) {
        // A restart needs a long press, so that it can't happen by accident
        InputType yes = p->fix == FixRestart ? InputTypeLong : InputTypeShort;
        if(e->key == InputKeyOk && e->type == yes) {
            send_job(p);
        } else if(e->key == InputKeyBack && e->type == InputTypeShort) {
            p->job = JobIdle;
        }
        return true;
    }
    if(p->job != JobIdle) {
        if(e->type != InputTypeShort || p->job == JobSending) return true;
        if(p->job == JobDone && p->fix == FixStop) return false;
        p->job = JobIdle;
        return true;
    }
    if(p->page == PAGE_ZOMB && p->live && (e->type == InputTypeShort || e->type == InputTypeRepeat || (e->type == InputTypeLong && e->key == InputKeyOk))) {
        const ZKey k = e->key == InputKeyUp ? ZUp : e->key == InputKeyDown ? ZDown : e->key == InputKeyLeft ? ZLeft : e->key == InputKeyRight ? ZRight : e->key == InputKeyOk ? ZOk : ZBack;
        if((e->type != InputTypeRepeat || p->z.pan) && zomb_key(p, k, e->type == InputTypeLong)) return true;
    }
    if(e->type == InputTypeLong && e->key == InputKeyOk && p->live) {
        if(p->page == PAGE_DRIVE && p->drive.view == VIEW_CODES) {
            drive_clear(p);
        } else if(p->page == PAGE_CODES) {
            Code codes[CODES];
            uint8_t n = pc_codes(p, codes, CODES);
            if(n) {
                if(p->sel >= n) p->sel = n - 1;
                pc_clear(p, &codes[p->sel]);
                if(p->sel) p->sel--;
            } else
                pc_unclear(p);
        }
        return true;
    }
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return true;
    switch(e->key) {
    case InputKeyRight:
        pc_turn(p, 1);
        break;
    case InputKeyLeft:
        pc_turn(p, -1);
        break;
    case InputKeyUp:
        if(p->page == PAGE_GRAPH) p->series = (p->series + 3) % 4;
        if(p->page == PAGE_CODES && p->sel) p->sel--;
        if(p->page == PAGE_DRIVE) drive_turn(p, -1, e->type == InputTypeRepeat);
        if(p->page == PAGE_GAME && p->game.sheet) p->game.sheet--;
        if(p->page == PAGE_SETTINGS) p->set_sel = (p->set_sel + pc_rows(p->folder) - 1) % pc_rows(p->folder);
        break;
    case InputKeyDown:
        if(p->page == PAGE_GRAPH) p->series = (p->series + 1) % 4;
        if(p->page == PAGE_SETTINGS) p->set_sel = (p->set_sel + 1) % pc_rows(p->folder);
        if(p->page == PAGE_DRIVE) drive_turn(p, 1, e->type == InputTypeRepeat);
        if(p->page == PAGE_GAME && p->game.sheet + 1 < recap_sheets(p)) p->game.sheet++;
        if(p->page == PAGE_CODES) {
            Code codes[CODES];
            if(p->sel + 1 < pc_codes(p, codes, CODES)) p->sel++;
        }
        break;
    case InputKeyOk:
        if(e->type != InputTypeShort || !p->live) break;
        if(p->page == PAGE_CODES) {
            Code codes[CODES];
            uint8_t n = pc_codes(p, codes, CODES);
            if(n) {
                if(p->sel >= n) p->sel = n - 1;
                p->fix = codes[p->sel].fix;
                p->job = JobConfirm;
            }
        } else if(p->page == PAGE_SETTINGS) {
            pc_open(p);
        } else if(p->page == PAGE_DRIVE) {
            if(p->drive.view != VIEW_CODES) drive_reset(&p->drive); // OK is for the codes on that one
        } else if(p->page == PAGE_GAME) {
            if(p->game.recap) game_leave(p);
        } else if(p->page == PAGE_QUIT) {
            // The page itself is the question, so one press is enough
            p->fix = FixStop;
            send_job(p);
        } else {
            pc_reset_peaks(p);
        }
        break;
    case InputKeyBack:
        return pc_close(p); // out of a folder first, and out of the app after that
    default:
        break;
    }
    return true;
}

