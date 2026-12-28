    wstring treePath(POINT screen) {
        TVHITTESTINFO hit{};
        hit.pt = screen;
        ScreenToClient(pinnedTree, &hit.pt);
        auto pin = TreeView_HitTest(pinnedTree, &hit);
        if (bookmarks.contains(pin))
            return bookmarks[pin];
        hit.pt = screen;
        ScreenToClient(tree, &hit.pt);
        auto id = TreeView_HitTest(tree, &hit);
        return nodes.contains(id) ? nodes[id] : L"";
    }

    void markNode(HWND target, HTREEITEM item) {
        if (target == hoverTree && item == hoverNode)
            return;
        if (hoverTree)
            TreeView_SelectDropTarget(hoverTree, nullptr);
        hoverNode = item;
        hoverTree = target;
        expandAt = GetTickCount64() + 650;
        if (hoverTree)
            TreeView_SelectDropTarget(hoverTree, hoverNode);
    }
    void clearDrag() {
        KillTimer(win, 3);
        markNode(nullptr, nullptr);
        dropIndex = -1;
        dragEffect = 0;
        highlightPath.clear();
        repaint();
    }
    wstring dropDestination(POINT point) {
        dropIndex = -1;
        for (auto control : {tree, pinnedTree}) {
            if (!sidebar)
                break;
            TVHITTESTINFO t{};
            t.pt = point;
            MapWindowPoints(win, control, &t.pt, 1);
            RECT r;
            GetClientRect(control, &r);
            if (!PtInRect(&r, t.pt))
                continue;
            auto id = TreeView_HitTest(control, &t);
            auto &lookup = control == tree ? nodes : bookmarks;
            if (lookup.contains(id) && !Network::container(lookup.at(id))) {
                markNode(control, id);
                return highlightPath = lookup.at(id);
            }
            markNode(control, nullptr);
            return highlightPath = L"";
        }
        markNode(nullptr, nullptr);
        if (point.x < left || point.x >= width || point.y < top || point.y >= bottom)
            return highlightPath = L"";
        int i = hit(point);
        if (i >= 0 && items[i].folder)
            dropIndex = i;
        auto dest = dropIndex < 0 ? path : items[dropIndex].file.path;
        return highlightPath = Network::container(dest) ? L"" : dest;
    }
    void dragTimer() {
        if (hoverTree) {
            POINT pt = dragPoint;
            MapWindowPoints(win, hoverTree, &pt, 1);
            RECT r;
            GetClientRect(hoverTree, &r);
            if (pt.y < px(18))
                SendMessageW(hoverTree, WM_VSCROLL, SB_LINEUP, 0);
            else if (pt.y > r.bottom - px(18))
                SendMessageW(hoverTree, WM_VSCROLL, SB_LINEDOWN, 0);
            else if (hoverTree == tree && hoverNode && GetTickCount64() >= expandAt) {
                expandAt = ULLONG_MAX;
                TreeView_Expand(tree, hoverNode, TVE_EXPAND);
            }
        } else if (dragPoint.x >= left && dragPoint.y > top && dragPoint.y < bottom) {
            if (dragPoint.y < top + px(26))
                scroll(offset - px(30));
            if (dragPoint.y > bottom - px(26))
                scroll(offset + px(30));
        }
    }
    void movePin() {
        auto pin = dragPin;
        auto destination = hoverTree == pinnedTree && bookmarks.contains(hoverNode) ? bookmarks.at(hoverNode) : L"";
        ReleaseCapture();
        if (destination.empty() || pin == destination)
            return;
        auto a = find(favorites.begin(), favorites.end(), pin),
             b = find(favorites.begin(), favorites.end(), destination);
        if (a == favorites.end() || b == favorites.end())
            return;
        if (a < b)
            rotate(a, a + 1, b + 1);
        else
            rotate(b, a, a + 1);
        savePins();
    }
