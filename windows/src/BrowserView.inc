    void layout() {
        RECT client;
        GetClientRect(win, &client);
        width = client.right;
        height = client.bottom;
        headerY = px(38);
        top = headerY + (details ? px(26) : 0);
        statusY = height - px(24);
        bottom = statusY;
        left = !sidebar ? 0 : clamp(px(split), px(125), max(px(125), width - px(310)));
        int barHeight = GetSystemMetricsForDpi(SM_CYHSCROLL, dpi);
        bool showScroll = details && columnX(5) + xScroll > width;
        if (showScroll) {
            bottom -= barHeight;
            MoveWindow(horizontal, left, bottom, width - left, barHeight, TRUE);
            SCROLLINFO si{
                sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS, 0, columnX(5) + xScroll - left - 1, UINT(width - left),
                xScroll};
            SetScrollInfo(horizontal, SB_CTL, &si, TRUE);
            xScroll = GetScrollPos(horizontal, SB_CTL);
        } else
            xScroll = 0;
        ShowWindow(horizontal, showScroll ? SW_SHOW : SW_HIDE);
        int pinsHeight = min(px(22) * (1 + int(favorites.size())) + px(2), max(px(24), (bottom - top) / 3));
        if (sidebar) {
            MoveWindow(pinnedTree, px(3), headerY + px(3), left - px(6), pinsHeight, TRUE);
            MoveWindow(tree, px(3), headerY + px(8) + pinsHeight, left - px(6),
                       max(0, statusY - headerY - px(10) - pinsHeight), TRUE);
        }
        for (auto control : {tree, pinnedTree})
            ShowWindow(control, sidebar ? SW_SHOWNA : SW_HIDE);
        buttons.clear();
        bool compact = width < px(860);
        int x = px(4);
        for (int id : {Back, Forward, Parent, Choose, Sidebar}) {
            if (compact && (id == Choose || id == Sidebar))
                continue;
            buttons[id] = {x, px(6), x + px(26), px(32)};
            x += px(28);
        }
        int right = width - px(5);
        auto tool = [&](int id, int size = 26) {
            buttons[id] = {right - px(size), px(6), right, px(32)};
            right -= px(size + 2);
        };
        tool(compact ? More : Options);
        tool(DetailsView);
        tool(Grid);
        right -= px(4);
        tool(Sort, compact ? 26 : 62);
        tool(FilterMenu, compact ? 26 : 132);
        if (scanning || duplicatesOnly)
            tool(Duplicates);
        right -= px(3);
        if (searchOpen) {
            int span = clamp(width / 5, px(138), px(250));
            searchBox = {right - span, px(5), right, px(33)};
            buttons[ClearSearch] = {right - px(24), px(7), right - px(2), px(31)};
            MoveWindow(search, searchBox.left + px(8), px(11), span - px(34), px(18), TRUE);
            right = searchBox.left - px(5);
        } else
            tool(ShowSearch);
        ShowWindow(search, searchOpen ? SW_SHOWNA : SW_HIDE);
        addressBox = {x + px(4), px(5), right - px(3), px(33)};
        buttons[Favorite] = {addressBox.right - px(27), px(7), addressBox.right - px(2), px(31)};
        MoveWindow(address, addressBox.left + px(7), px(11), max(1, int(addressBox.right - addressBox.left) - px(36)),
                   px(18), TRUE);
        ShowWindow(address, editingAddress ? SW_SHOWNA : SW_HIDE);
        if (!details) {
            buttons[Smaller] = {width - px(118), bottom + 1, width - px(94), height - 1};
            buttons[Larger] = {width - px(32), bottom + 1, width - px(8), height - 1};
        }
        int room = max(1, width - left - px(20));
        cols = max(1, room / px(side));
        cell = room / cols;
        row = px(side * 3 / 4 + (names ? 42 : 18));
        if (details) {
            cols = 1;
            cell = room;
            row = px(24);
        }
        scroll(offset);
    }
    RECT rect(int i) const {
        if (details) {
            int y = top + i * row - offset;
            return {left, y, width, y + row};
        }
        int x = left + px(10) + (i % cols) * cell, y = top + px(10) + (i / cols) * row - offset;
        return {x + px(3), y + px(3), x + cell - px(3), y + row - px(3)};
    }
    int hit(POINT p) const {
        if (details) {
            if (p.y < top || p.y >= bottom || p.x < left || p.x >= columnX(5))
                return -1;
            int index = (p.y - top + offset) / row;
            return index < count() ? index : -1;
        }
        if (p.y < top || p.y >= bottom || p.x < left + px(10))
            return -1;
        int i = ((p.y - top - px(10) + offset) / row) * cols + (p.x - left - px(10)) / cell;
        if (i < 0 || i >= count())
            return -1;
        auto box = rect(i);
        return PtInRect(&box, p) ? i : -1;
    }
    void scroll(int y) {
        int total = ((count() + cols - 1) / cols) * row + (details ? 0 : px(20));
        int page = max(1, bottom - top);
        if (!loading)
            offset = clamp(y, 0, max(0, total - page));
        SCROLLINFO si{sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL, 0, total - 1, UINT(page),
                      offset};
        SetScrollInfo(win, SB_VERT, &si, TRUE);
        repaint();
        schedule();
    }
    void ensure(int i) {
        auto r = rect(i);
        if (r.top < top)
            scroll(offset + r.top - top - px(6));
        else if (r.bottom > bottom)
            scroll(offset + r.bottom - bottom + px(6));
        else
            repaint();
    }

    void schedule() {
        if (loading || !count() || !IsWindowVisible(win) || Network::container(path) ||
            (remote && (resolving || scanning || (!details && !metaPending.empty()))))
            return;
        int start = max(0, (offset - px(10)) / row) * cols;
        int end = min(count(), ((offset + bottom - top + (details ? 0 : px(10)) + row - 1) / row) * cols);
        size_t limit = remote ? 1 : 2;
        if (details) {
            for (int i = start; i < end && metaPending.size() < limit; ++i)
                metadata(i);
            return;
        }
        erase_if(previews, [&](auto &p) { return p.first < start - cols || p.first >= end + cols; });
        for (int i = start; i < end && pending.size() < limit; ++i) {
            if ((remote && items[i].folder) || items[i].other || previews.contains(i) || pending.contains(i))
                continue;
            pending.insert(i);
            background([this, q = inbox, gen = inbox->generation.load(), item = items[i], i] {
                auto pixels = thumbnails(item, [&] { return gen != q->generation; });
                if (gen != q->generation)
                    return;
                q->post([this, i, gen, pixels = move(pixels)]() mutable {
                    if (gen != inbox->generation)
                        return;
                    pending.erase(i);
                    previews[i] = move(pixels);
                    auto r = rect(i);
                    InvalidateRect(win, &r, FALSE);
                    if (remote)
                        repaint();
                    schedule();
                });
            });
        }
    }

    void paint() {
        PAINTSTRUCT ps{};
        HDC out = BeginPaint(win, &ps);
        // A decoded thumbnail normally invalidates only one cell, even on a 4K monitor.
        const RECT &area = ps.rcPaint;
        int w = area.right - area.left, h = area.bottom - area.top;
        if (w <= 0 || h <= 0) {
            EndPaint(win, &ps);
            return;
        }
        HDC dc = CreateCompatibleDC(out);
        auto bmp = CreateCompatibleBitmap(out, w, h);
        auto old = SelectObject(dc, bmp);
        SetViewportOrgEx(dc, -area.left, -area.top, nullptr);
        SetBkMode(dc, TRANSPARENT);
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        auto box = [&](RECT r, COLORREF c, int radius = 0) {
            SetDCBrushColor(dc, c);
            auto brush = GetStockObject(DC_BRUSH);
            if (!radius)
                FillRect(dc, &r, HBRUSH(brush));
            else {
                SelectObject(dc, GetStockObject(NULL_PEN));
                SelectObject(dc, brush);
                RoundRect(dc, r.left, r.top, r.right + 1, r.bottom + 1, px(radius), px(radius));
            }
        };
        auto text = [&](RECT r, const wstring &value, COLORREF color, HFONT face, int align = DT_CENTER) {
            SelectObject(dc, face);
            SetTextColor(dc, color);
            DrawTextW(dc, value.c_str(), -1, &r, DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | align);
        };
        box({0, 0, width, height}, panel);
        box({0, headerY - 1, width, statusY + 1}, line);
        if (sidebar)
            box({0, headerY, left - 1, statusY}, panel);
        box({left, top, width, bottom}, bg);
        auto editFrame = [&](RECT r, bool focused) {
            box(r, focused ? accent : line, 9);
            InflateRect(&r, -1, -1);
            box(r, input, 8);
        };
        editFrame(addressBox, editingAddress);
        if (searchOpen)
            editFrame(searchBox, GetFocus() == search);
        crumbs.clear();
        if (!editingAddress) {
            auto paths = Network::ancestors(path);
            vector<pair<wstring, int>> labels;
            SelectObject(dc, font);
            int room = addressBox.right - addressBox.left - px(60);
            int total = 0;
            for (auto &dir : paths) {
                wstring label = dir == Network::root       ? tr(L"Réseau", L"Network")
                                : driveNames.contains(dir) ? driveNames.at(dir)
                                                           : leaf(dir);
                if (label.empty())
                    label = dir;
                SIZE size{};
                GetTextExtentPoint32W(dc, label.c_str(), int(label.size()), &size);
                labels.emplace_back(label, int(size.cx) + px(12));
                total += labels.back().second + px(10);
            }
            int x = addressBox.left + px(4);
            size_t start = 0;
            while (start + 1 < labels.size() && total > room) {
                total -= labels[start++].second + px(10);
            }
            if (start) {
                text({x, px(5), x + px(20), px(33)}, L"…", muted, font);
                x += px(20);
            }
            for (size_t i = start; i < labels.size(); ++i) {
                auto &[label, w] = labels[i];
                RECT r{x, px(8), min<LONG>(x + w, addressBox.right - px(48)), px(30)};
                if (r.right <= r.left)
                    break;
                crumbs.emplace_back(r, paths[i]);
                if (hotCrumb == int(i - start))
                    box(r, over, 5);
                text(r, label, i + 1 == labels.size() ? fg : muted, font);
                x = r.right;
                if (i + 1 < labels.size()) {
                    text({x, px(6), x + px(10), px(32)}, L"›", muted, bold);
                    x += px(10);
                }
            }
        }
        for (auto [id, r] : buttons) {
            bool active = (id == Grid && !details) || (id == DetailsView && details) || id == Duplicates ||
                          (id == FilterMenu && filter != Catalog::Filter::Media);
            if (active)
                box(r, highlight, 7);
            bool enabled = (id != Back || position > 0) && (id != Forward || position + 1 < int(history.size()));
            if (id == hot && enabled && !active)
                box(r, over, 7);
            const wchar_t *glyph = L"";
            COLORREF c = active ? accent : enabled ? fg : muted;
            switch (id) {
            case ShowSearch:
                glyph = L"\xE721";
                break;
            case Sidebar:
                glyph = L"\xE700";
                break;
            case More:
                glyph = L"\xE712";
                break;
            case FilterMenu:
                if (width >= px(860)) {
                    text(r, wstring(filterName(int(filter))) + L"   ▾", c, font);
                    continue;
                }
                glyph = L"\xE71C";
                break;
            case Duplicates:
                glyph = L"\xE711";
                break;
            case Grid:
                glyph = L"\xE80A";
                break;
            case DetailsView:
                glyph = L"\xE8FD";
                break;
            case ClearSearch:
                glyph = L"\xE711";
                break;
            case Back:
                glyph = L"\xE72B";
                break;
            case Forward:
                glyph = L"\xE72A";
                break;
            case Parent:
                glyph = L"\xE74A";
                break;
            case Choose:
                glyph = L"\xE838";
                break;
            case Options:
                glyph = L"\xE713";
                break;
            case Favorite:
                glyph = pinned(path) ? L"\xE735" : L"\xE734";
                if (pinned(path))
                    c = RGB(223, 156, 22);
                break;
            case Sort:
                if (width >= px(860)) {
                    text({r.left + px(21), r.top, r.right, r.bottom}, tr(L"Tri ▾", L"Sort ▾"), fg, font);
                    r.right = r.left + px(23);
                }
                glyph = L"\xE8CB";
                break;
            case Smaller:
                glyph = L"\xE738";
                break;
            case Larger:
                glyph = L"\xE710";
                break;
            }
            text(r, glyph, c, icons);
        }
        if (!details)
            text({width - px(94), bottom, width - px(32), height}, to_wstring(side) + L" px", muted, font);
        auto number = [](int n, const wchar_t *name) { return to_wstring(n) + L" " + name + (n == 1 ? L"" : L"s"); };
        wstring status = number(folders, tr(L"dossier", L"folder")) + L"     •     " +
                         number(count() - folders - videos - others, L"photo") + L"     •     " +
                         number(videos, tr(L"vidéo", L"video"));
        if (others)
            status += L"   •   " + number(others, tr(L"autre", L"other"));
        if (duplicatesOnly)
            status = number(matches.groups, tr(L"groupe", L"group")) + L"   •   " +
                     number(count(), tr(L"fichier", L"file")) +
                     (matches.skipped ? L"   •   " + to_wstring(matches.skipped) + tr(L" non vérifiés", L" unchecked")
                                      : L"");
        if (selection.size())
            status += L"      |      " + (french ? number(int(selection.size()), L"sélectionné")
                                                 : to_wstring(selection.size()) + L" selected");
        if (selection.size()) {
            uint64_t bytes = 0;
            for (int i : selection)
                bytes += items[i].file.size;
            status += L"   •   " + Catalog::size(bytes);
        }
        if (!networkJobs.empty())
            status = tr(L"Recherche sur le réseau…", L"Looking for network folders…");
        else if (!networkNote.empty())
            status = networkNote;
        else if (remote && !loading && (!pending.empty() || !metaPending.empty()))
            status += tr(L"    •    Chargement…", L"    •    Loading…");
        if (scanning)
            status = tr(L"Comparaison des fichiers…", L"Comparing files…");
        if (resolving)
            status = tr(L"Lecture des dimensions…", L"Reading dimensions…");
        if (dragEffect)
            status = (dragEffect & DROPEFFECT_MOVE ? tr(L"Déplacer vers ", L"Move to ")
                                                   : tr(L"Copier vers ", L"Copy to ")) +
                     highlightPath;
        text({px(17), statusY, width - px(details ? 12 : 148), height},
             loading ? tr(L"Chargement…", L"Loading…") : status, muted, font, DT_LEFT);
        if (details) {
            IntersectClipRect(dc, left, headerY, width, bottom);
            box({left, headerY, width, top - 1}, panel);
            for (int i = 0; i < 5; i++) {
                RECT r{columnX(i) + px(12), headerY, columnX(i + 1) - px(6), top};
                auto title = wstring(column(i)) + (sortedIndex() == i ? (descending ? L"   ▾" : L"   ▴") : L"");
                text(r, title, sortedIndex() == i ? accent : fg, bold, DT_LEFT);
                box({columnX(i + 1) - 1, headerY + px(6), columnX(i + 1), top - px(6)}, line);
            }
        }
        IntersectClipRect(dc, left, top, width, bottom);
        if (!count())
            text({left + px(10), top, width - px(10), bottom},
                 loading         ? tr(L"Chargement…", L"Loading…")
                 : error.empty() ? (duplicatesOnly ? tr(L"Aucun doublon détecté", L"No duplicates found")
                                                   : tr(L"Aucun élément à afficher", L"No matching items"))
                                 : error,
                 muted, font);
        auto image = [&](const Tile &tile, RECT r) {
            double ratio = min(double(r.right - r.left) / tile.width, double(r.bottom - r.top) / tile.height);
            int w = max(1, int(tile.width * ratio)), h = max(1, int(tile.height * ratio));
            BITMAPINFO b{};
            auto &info = b.bmiHeader;
            info.biSize = sizeof(info);
            info.biWidth = tile.width;
            info.biHeight = -tile.height;
            info.biPlanes = 1;
            info.biBitCount = 32;
            StretchDIBits(dc, (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, 0, 0, tile.width,
                          tile.height, tile.bgra.data(), &b, DIB_RGB_COLORS, SRCCOPY);
        };
        for (int i = max(0, (offset - px(10)) / row) * cols; i < count(); ++i) {
            auto r = rect(i);
            if (r.top >= bottom)
                break;
            RECT invalid;
            if (!IntersectRect(&invalid, &r, &ps.rcPaint))
                continue;
            bool selected = selection.contains(i) || dropIndex == i;
            auto &e = items[i];
            wstring label = leaf(e.file.path);
            if (duplicatesOnly)
                label = L"[" + to_wstring(matches.group.at(e.file.path)) + L"]  " + label;
            if (details) {
                if (selected || hover == i)
                    box(r, selected ? highlight : over);
                if (selected)
                    box({left, r.top + px(4), left + px(3), r.bottom - px(4)}, accent, 4);
                auto found = info.find(e.file.path);
                wstring res = e.folder || e.other ? L"" : found == info.end() ? L"…" : found->second.resolution();
                wstring values[] = {label, e.folder ? L"" : Catalog::size(e.file.size), Catalog::date(e.file.created),
                                    Catalog::date(e.file.modified), res};
                text({columnX(0) + px(4), r.top, columnX(0) + px(35), r.bottom},
                     e.folder  ? L"\xE8B7"
                     : e.other ? L"\xE8A5"
                     : e.video ? L"\xE714"
                               : L"\xEB9F",
                     e.folder  ? RGB(223, 163, 50)
                     : e.video ? RGB(165, 129, 223)
                     : e.other ? muted
                               : accent,
                     icons);
                for (int c = 0; c < 5; c++) {
                    RECT area{columnX(c) + px(c ? 12 : 37), r.top, columnX(c + 1) - px(10), r.bottom};
                    text(area, values[c], c ? muted : fg, !c && e.folder ? bold : font, c == 1 ? DT_RIGHT : DT_LEFT);
                }
                continue;
            }
            if (selected || hover == i)
                box(r, selected ? highlight : over, 12);
            if (selected)
                box({r.left, r.top + px(12), r.left + px(3), r.bottom - px(12)}, accent, 3);
            InflateRect(&r, -px(8), -px(7));
            if (names || e.folder || e.other || duplicatesOnly) {
                text({r.left, r.bottom - px(21), r.right, r.bottom}, label, selected ? accent : fg,
                     e.folder ? bold : font);
                r.bottom -= px(26);
            }
            auto it = previews.find(i);
            if (e.other) {
                box(r, panel, 9);
                text(r, L"\xE8A5  " + Navigator::extensionOf(e.file.path), muted, bold);
            } else if (e.folder) {
                box({r.left, r.top, r.left + (r.right - r.left) * 4 / 10, r.top + px(16)}, RGB(223, 162, 52), 9);
                r.top += px(7);
                box(r, RGB(244, 190, 83), 11);
                InflateRect(&r, -px(5), -px(5));
                if (it != previews.end() && it->second.size()) {
                    box(r, RGB(45, 46, 49), 6);
                    int x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2, j = 0;
                    for (auto &tile : it->second) {
                        RECT part = {j % 2 ? x : r.left, j >= 2 ? y : r.top, j % 2 ? r.right : x,
                                     j >= 2 ? r.bottom : y};
                        InflateRect(&part, -1, -1);
                        image(tile, it->second.size() == 1 ? r : part);
                        ++j;
                    }
                }
            } else {
                if (it != previews.end() && !it->second.empty())
                    image(it->second.front(), r);
                else {
                    box(r, panel, 9);
                    text(r, it == previews.end() ? L"…" : Navigator::extensionOf(e.file.path), muted, font);
                }
                if (e.video) {
                    int sec = it == previews.end() || it->second.empty() ? 0 : it->second[0].seconds;
                    wstring label = L"▶";
                    if (sec)
                        label += L"  " + to_wstring(sec / 60) + (sec % 60 < 10 ? L":0" : L":") + to_wstring(sec % 60);
                    RECT tag{r.right - px(sec ? 80 : 26), r.bottom - px(23), r.right, r.bottom};
                    box(tag, RGB(20, 21, 25), 8);
                    text(tag, label, RGB(255, 255, 255), bold);
                }
            }
        }
        if (rubber) {
            SetDCBrushColor(dc, accent);
            FrameRect(dc, &marquee, HBRUSH(GetStockObject(DC_BRUSH)));
        }
        BitBlt(out, area.left, area.top, w, h, dc, area.left, area.top, SRCCOPY);
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        EndPaint(win, &ps);
    }
