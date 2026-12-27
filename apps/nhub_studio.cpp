#include "nhub.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef NHUB_HAS_NUI
#include "nui_win32.hpp"
#endif
#else
#include <gtk/gtk.h>
#ifdef NHUB_HAS_NUI
#include "nui_gtk3.hpp"
#endif
#endif

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct AppViewItem {
  std::string id;
  std::string repo;
  unsigned short port = 0U;
  size_t linux_bins = 0U;
  size_t win_bins = 0U;
  size_t installed_bins = 0U;
  size_t target_bins = 0U;
  std::string description;
  std::string releases_url;
};

struct HubSnapshot {
  std::string organization = "N2FlowJS";
  std::string source = "built-in";
  std::string bin_dir = ".";
  size_t total_installed = 0U;
  size_t total_bins = 0U;
  std::vector<AppViewItem> apps;
};

HubSnapshot load_hub_snapshot(const char *registry_path = "registry/apps.json",
                              const char *bin_dir = ".") {
  HubSnapshot snap;
  snap.bin_dir = (bin_dir && bin_dir[0] != '\0') ? bin_dir : ".";
#ifdef _WIN32
  const bool is_windows = true;
#else
  const bool is_windows = false;
#endif
  nhub_registry_t reg;
  if (nhub_registry_load_file(registry_path, &reg)) {
    snap.organization = reg.organization;
    snap.source = registry_path;
    for (size_t i = 0U; i < reg.app_count; i++) {
      const nhub_registry_app_t *a = &reg.apps[i];
      AppViewItem item;
      item.id = a->id;
      item.repo = a->repo;
      item.port = a->default_port;
      item.linux_bins = a->linux_bin_count;
      item.win_bins = a->windows_bin_count;
      item.target_bins = is_windows ? a->windows_bin_count : a->linux_bin_count;
      item.installed_bins = nhub_count_installed_bins(a, snap.bin_dir.c_str(), is_windows);
      item.description = a->description;
      item.releases_url = std::string("https://github.com/") + a->repo + "/releases";
      snap.total_installed += item.installed_bins;
      snap.total_bins += item.target_bins;
      snap.apps.push_back(item);
    }
    nhub_registry_free(&reg);
    return snap;
  }

  size_t count = 0U;
  const nhub_app_entry_t *builtin = nhub_builtin_apps(&count);
  for (size_t i = 0U; i < count; i++) {
    AppViewItem item;
    item.id = builtin[i].id;
    item.repo = builtin[i].repo;
    item.port = builtin[i].default_port;
    item.description = builtin[i].summary;
    item.releases_url = std::string("https://github.com/") + builtin[i].repo + "/releases";
    snap.apps.push_back(item);
  }
  return snap;
}

}  // namespace

#ifdef _WIN32

namespace {

constexpr int ID_BTN_THEME = 101;
constexpr int ID_BTN_BASE = 200;

struct WinState {
  bool dark = false;
  HubSnapshot snap;
#ifdef NHUB_HAS_NUI
  nui::win32::Win32Theme theme;
#endif
  HWND btn_theme = nullptr;
  std::vector<HWND> btn_releases;
};

static WinState g_win;

void paint_hub_window(HWND hwnd, HDC hdc) {
  RECT rc;
  GetClientRect(hwnd, &rc);
  int w = rc.right - rc.left;
#ifdef NHUB_HAS_NUI
  const nui::Palette &p = g_win.theme.palette;
  FillRect(hdc, &rc, g_win.theme.br_bg);
  nui::draw_stripe(hdc, w, p);

  RECT header = {0, 4, w, 68};
  FillRect(hdc, &header, g_win.theme.br_surface);
  RECT hline = {0, 68, w, 69};
  HBRUSH br_bd = CreateSolidBrush(p.border);
  FillRect(hdc, &hline, br_bd);
  DeleteObject(br_bd);

  SetBkMode(hdc, TRANSPARENT);
  HFONT oldf = reinterpret_cast<HFONT>(SelectObject(hdc, g_win.theme.font_title));
  SetTextColor(hdc, p.accent_text);
  TextOutW(hdc, 20, 14, L"nhub — N2FlowJS Hub", 19);
  SelectObject(hdc, g_win.theme.font_mono);
  SetTextColor(hdc, p.text_muted);
  TextOutW(hdc, 20, 40, L"Central Updater, SHA-256 Verifier & Launcher", 44);

  RECT badge_rc = {w - 220, 22, w - 130, 48};
  nui::win32::draw_badge(hdc, badge_rc, L"READY", g_win.theme.font_bold, p, true);

  int y = 88;
  for (size_t i = 0; i < g_win.snap.apps.size(); i++) {
    RECT card = {20, y, w - 20, y + 76};
    nui::win32::draw_card(hdc, card, p);
    SelectObject(hdc, g_win.theme.font_bold);
    SetTextColor(hdc, p.accent_text);
    std::string line1 = g_win.snap.apps[i].id + "  (" + g_win.snap.apps[i].repo + ")  :" +
                        std::to_string(g_win.snap.apps[i].port) + "  [installed " +
                        std::to_string(g_win.snap.apps[i].installed_bins) + "/" +
                        std::to_string(g_win.snap.apps[i].target_bins) + "]";
    TextOutA(hdc, 36, y + 14, line1.c_str(), static_cast<int>(line1.size()));
    SelectObject(hdc, g_win.theme.font_ui);
    SetTextColor(hdc, p.text);
    TextOutA(hdc, 36, y + 38, g_win.snap.apps[i].description.c_str(),
             static_cast<int>(g_win.snap.apps[i].description.size()));
    y += 92;
  }
  SelectObject(hdc, oldf);
#else
  (void)w;
  HBRUSH br = CreateSolidBrush(RGB(243, 245, 248));
  FillRect(hdc, &rc, br);
  DeleteObject(br);
#endif
}

LRESULT CALLBACK hub_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE: {
#ifdef NHUB_HAS_NUI
      g_win.theme.init("nhub");
#endif
      RECT rc;
      GetClientRect(hwnd, &rc);
      int w = rc.right - rc.left;
      g_win.btn_theme = CreateWindowW(L"BUTTON", L"Dark", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      w - 116, 22, 92, 26, hwnd,
                                      reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_THEME)), nullptr, nullptr);
      int y = 88;
      for (size_t i = 0; i < g_win.snap.apps.size(); i++) {
        HWND b = CreateWindowW(L"BUTTON", L"Releases", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                               w - 126, y + 24, 90, 28, hwnd,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_BASE + static_cast<int>(i))),
                               nullptr, nullptr);
        g_win.btn_releases.push_back(b);
        y += 92;
      }
      return 0;
    }
    case WM_COMMAND: {
      int id = LOWORD(wp);
      if (id == ID_BTN_THEME) {
        g_win.dark = !g_win.dark;
#ifdef NHUB_HAS_NUI
        g_win.theme.set_dark(g_win.dark);
#endif
        SetWindowTextW(g_win.btn_theme, g_win.dark ? L"Light" : L"Dark");
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
      }
      if (id >= ID_BTN_BASE && static_cast<size_t>(id - ID_BTN_BASE) < g_win.snap.apps.size()) {
        const std::string &url = g_win.snap.apps[static_cast<size_t>(id - ID_BTN_BASE)].releases_url;
#ifdef NHUB_HAS_NUI
        (void)nui::win32::open_url_safe(url.c_str());
#else
        (void)url;
#endif
        return 0;
      }
      break;
    }
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC hdc = BeginPaint(hwnd, &ps);
      paint_hub_window(hwnd, hdc);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_DESTROY:
#ifdef NHUB_HAS_NUI
      g_win.theme.destroy();
#endif
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nShow) {
  g_win.snap = load_hub_snapshot();
  WNDCLASSW wc = {};
  wc.lpfnWndProc = hub_wndproc;
  wc.hInstance = hInst;
  wc.lpszClassName = L"NHubStudioWindow";
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  RegisterClassW(&wc);

  HWND hwnd = CreateWindowW(
      L"NHubStudioWindow",
      L"nhub — N2FlowJS Hub v" NHUB_VERSION_STR,
      WS_OVERLAPPEDWINDOW,
      CW_USEDEFAULT, CW_USEDEFAULT, 760, 440,
      nullptr, nullptr, hInst, nullptr);
  if (!hwnd) return 1;
  ShowWindow(hwnd, nShow);
  UpdateWindow(hwnd);

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return static_cast<int>(msg.wParam);
}

#else

namespace {

struct GtkHubState {
  bool dark = false;
  std::string registry_path = "registry/apps.json";
  std::string bin_dir = ".";
  GtkWidget *window = nullptr;
  GtkWidget *theme_btn = nullptr;
  GtkWidget *apps_box = nullptr;
  GtkWidget *kpi_count = nullptr;
  GtkWidget *kpi_source = nullptr;
  GtkWidget *kpi_installed = nullptr;
  HubSnapshot snap;
};

void on_open_releases(GtkButton *, gpointer data) {
  const char *url = static_cast<const char *>(data);
#ifdef NHUB_HAS_NUI
  nui::gtk3::open_url_safe(url);
#else
  if (url && url[0] != '\0') {
    (void)gtk_show_uri_on_window(nullptr, url, GDK_CURRENT_TIME, nullptr);
  }
#endif
}

void on_toggle_theme(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  st->dark = !st->dark;
#ifdef NHUB_HAS_NUI
  nui::gtk3::set_dark_mode(st->window, st->dark);
#endif
  gtk_button_set_label(GTK_BUTTON(st->theme_btn), st->dark ? "Light" : "Dark");
}

void populate_apps(GtkHubState *st) {
  GList *children = gtk_container_get_children(GTK_CONTAINER(st->apps_box));
  for (GList *it = children; it != nullptr; it = it->next) {
    gtk_widget_destroy(GTK_WIDGET(it->data));
  }
  g_list_free(children);

  std::string count_str = std::to_string(st->snap.apps.size());
  std::string installed_str =
      std::to_string(st->snap.total_installed) + " / " + std::to_string(st->snap.total_bins);
  gtk_label_set_text(GTK_LABEL(st->kpi_count), count_str.c_str());
  gtk_label_set_text(GTK_LABEL(st->kpi_source), st->snap.source.c_str());
  gtk_label_set_text(GTK_LABEL(st->kpi_installed), installed_str.c_str());

  for (const auto &app : st->snap.apps) {
    std::string heading = app.id + "  (" + app.repo + ")  :" + std::to_string(app.port);
#ifdef NHUB_HAS_NUI
    GtkWidget *card = nui::gtk3::make_card(heading.c_str());
#else
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *h = gtk_label_new(heading.c_str());
    gtk_widget_set_halign(h, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(card), h, FALSE, FALSE, 0);
#endif
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    std::string detail = app.description;
    if (app.target_bins > 0U) {
      detail += "  [installed " + std::to_string(app.installed_bins) + "/" +
                std::to_string(app.target_bins) + "]";
    }
    if (app.linux_bins > 0U || app.win_bins > 0U) {
      detail += "  [linux=" + std::to_string(app.linux_bins) +
                ", win=" + std::to_string(app.win_bins) + "]";
    }
    GtkWidget *desc = gtk_label_new(detail.c_str());
    gtk_label_set_line_wrap(GTK_LABEL(desc), TRUE);
    gtk_widget_set_halign(desc, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(row), desc, TRUE, TRUE, 0);

#ifdef NHUB_HAS_NUI
    GtkWidget *btn = nui::gtk3::make_primary_button("Releases");
#else
    GtkWidget *btn = gtk_button_new_with_label("Releases");
#endif
    g_signal_connect(btn, "clicked", G_CALLBACK(on_open_releases),
                     const_cast<char *>(app.releases_url.c_str()));
    gtk_box_pack_end(GTK_BOX(row), btn, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(card), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(st->apps_box), card, FALSE, FALSE, 0);
  }
  gtk_widget_show_all(st->apps_box);
}

void on_reload_registry(GtkButton *, gpointer data) {
  auto *st = static_cast<GtkHubState *>(data);
  st->snap = load_hub_snapshot(st->registry_path.c_str(), st->bin_dir.c_str());
  populate_apps(st);
}

std::string json_escape(const std::string &s) {
  std::string out;
  out.reserve(s.size() + 8U);
  for (unsigned char ch : s) {
    switch (ch) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (ch < 0x20U) {
          char esc[8];
          std::snprintf(esc, sizeof(esc), "\\u%04x", static_cast<unsigned int>(ch));
          out += esc;
        } else {
          out += static_cast<char>(ch);
        }
        break;
    }
  }
  return out;
}

}  // namespace

int main(int argc, char **argv) {
  std::string registry_path = "registry/apps.json";
  std::string bin_dir = ".";
  bool dump_status = false;
  bool got_positional_registry = false;

  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) {
      std::printf(
          "nhub-studio v%s\n"
          "Usage: %s [apps.json | --registry <apps.json>] [--bin-dir <dir>] [--dump-status]\n",
          NHUB_VERSION_STR, argv[0]);
      return 0;
    } else if (std::strcmp(arg, "--version") == 0 || std::strcmp(arg, "-v") == 0) {
      std::printf("nhub-studio %s\n", NHUB_VERSION_STR);
      return 0;
    } else if (std::strcmp(arg, "--dump-status") == 0) {
      dump_status = true;
    } else if (std::strcmp(arg, "--bin-dir") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --bin-dir\n");
        return 1;
      }
      bin_dir = argv[++i];
    } else if (std::strcmp(arg, "--registry") == 0) {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "Missing value for --registry\n");
        return 1;
      }
      registry_path = argv[++i];
      got_positional_registry = true;
    } else if (arg[0] == '-') {
      std::fprintf(stderr, "Unknown option: %s\n", arg);
      return 1;
    } else if (!got_positional_registry) {
      registry_path = arg;
      got_positional_registry = true;
    } else {
      std::fprintf(stderr, "Unexpected argument: %s\n", arg);
      return 1;
    }
  }

  if (dump_status) {
    HubSnapshot snap = load_hub_snapshot(registry_path.c_str(), bin_dir.c_str());
    std::string esc_org = json_escape(snap.organization);
    std::string esc_src = json_escape(snap.source);
    std::printf(
        "{\"organization\":\"%s\",\"source\":\"%s\",\"app_count\":%zu,"
        "\"total_installed\":%zu,\"total_bins\":%zu,\"apps\":[",
        esc_org.c_str(),
        esc_src.c_str(),
        snap.apps.size(),
        snap.total_installed,
        snap.total_bins);
    for (size_t i = 0U; i < snap.apps.size(); i++) {
      const auto &a = snap.apps[i];
      std::string esc_id = json_escape(a.id);
      std::string esc_repo = json_escape(a.repo);
      std::printf(
          "%s{\"id\":\"%s\",\"repo\":\"%s\",\"port\":%u,"
          "\"installed_bins\":%zu,\"target_bins\":%zu}",
          i == 0U ? "" : ",",
          esc_id.c_str(),
          esc_repo.c_str(),
          static_cast<unsigned>(a.port),
          a.installed_bins,
          a.target_bins);
    }
    std::printf("]}\n");
    return 0;
  }

  gtk_init(&argc, &argv);
#ifdef NHUB_HAS_NUI
  nui::gtk3::apply_studio_theme("nhub");
#endif

  GtkHubState st;
  st.registry_path = registry_path;
  st.bin_dir = bin_dir;
  st.snap = load_hub_snapshot(st.registry_path.c_str(), st.bin_dir.c_str());

  st.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(st.window), "nhub — N2FlowJS Hub v" NHUB_VERSION_STR);
  gtk_window_set_default_size(GTK_WINDOW(st.window), 780, 480);
  g_signal_connect(st.window, "destroy", G_CALLBACK(gtk_main_quit), nullptr);

  GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_add(GTK_CONTAINER(st.window), root);

#ifdef NHUB_HAS_NUI
  gtk_box_pack_start(GTK_BOX(root), nui::gtk3::make_stripe(), FALSE, FALSE, 0);
#endif

  GtkWidget *right_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
#ifdef NHUB_HAS_NUI
  gtk_box_pack_start(GTK_BOX(right_box), nui::gtk3::make_badge("READY", true), FALSE, FALSE, 0);
#endif
  GtkWidget *reload_btn = gtk_button_new_with_label("Reload");
  g_signal_connect(reload_btn, "clicked", G_CALLBACK(on_reload_registry), &st);
  gtk_box_pack_start(GTK_BOX(right_box), reload_btn, FALSE, FALSE, 0);

  st.theme_btn = gtk_button_new_with_label("Dark");
  g_signal_connect(st.theme_btn, "clicked", G_CALLBACK(on_toggle_theme), &st);
  gtk_box_pack_start(GTK_BOX(right_box), st.theme_btn, FALSE, FALSE, 0);

#ifdef NHUB_HAS_NUI
  gtk_box_pack_start(
      GTK_BOX(root),
      nui::gtk3::make_header("nhub — N2FlowJS Hub", "Central Updater, SHA-256 Verifier & Launcher", right_box),
      FALSE, FALSE, 0);
#else
  gtk_box_pack_start(GTK_BOX(root), right_box, FALSE, FALSE, 8);
#endif

  GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
  gtk_container_set_border_width(GTK_CONTAINER(body), 16);
  gtk_box_pack_start(GTK_BOX(root), body, TRUE, TRUE, 0);

  GtkWidget *kpi_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_box_set_homogeneous(GTK_BOX(kpi_row), TRUE);
#ifdef NHUB_HAS_NUI
  gtk_box_pack_start(GTK_BOX(kpi_row), nui::gtk3::make_kpi_card("Managed Apps", "0", &st.kpi_count), TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), nui::gtk3::make_kpi_card("Installed Bins", "0 / 0", &st.kpi_installed), TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), nui::gtk3::make_kpi_card("Registry Source", "-", &st.kpi_source), TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), nui::gtk3::make_kpi_card("SHA-256 Engine", "FIPS 180-4"), TRUE, TRUE, 0);
#else
  st.kpi_count = gtk_label_new("0");
  st.kpi_installed = gtk_label_new("0 / 0");
  st.kpi_source = gtk_label_new("-");
  gtk_box_pack_start(GTK_BOX(kpi_row), st.kpi_count, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), st.kpi_installed, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(kpi_row), st.kpi_source, TRUE, TRUE, 0);
#endif
  gtk_box_pack_start(GTK_BOX(body), kpi_row, FALSE, FALSE, 0);

  st.apps_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_box_pack_start(GTK_BOX(body), st.apps_box, TRUE, TRUE, 0);

  populate_apps(&st);
  gtk_widget_show_all(st.window);
  gtk_main();
  return 0;
}

#endif
