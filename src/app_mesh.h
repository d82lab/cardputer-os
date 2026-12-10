// D82 Air - Mesh app (C6L / Meshtastic node Bluetooth-on)
// A kapcsolat a háttérben is él: üzenet jöhet, miközben más app fut.
#pragma once
#include "core.h"
#include "mesh.h"
#include "mesh_ui.h"

static bool meshStarted = false;
static void meshStart() {
  if (meshStarted) return;
  mesh::begin();
  meshStarted = true;
}

struct MeshApp : App {
  bool inside = false;
  const char* title() override { return "Mesh"; }
  bool keepAwake() override { return gl::scr == gl::SC_PIN || (inside && gl::scr == gl::SC_HUNT); }

  void enter() override {
    meshStart();
    inside = true;
    gl::wantExit = false;
    mesh::LinkState st = mesh::state();
    if (st == mesh::L_READY) gl::go(gl::SC_HOME);
    else if (st == mesh::L_NEED_PIN) { gl::pinBuf = ""; gl::go(gl::SC_PIN); }
    else if (st != mesh::L_IDLE) gl::go(gl::SC_LINK);
    else if (mesh::connectSaved()) gl::go(gl::SC_LINK);
    else { mesh::startScan(); gl::go(gl::SC_SCAN); }
  }
  void leave() override {
    inside = false;
    if (mesh::state() == mesh::L_SCANNING) mesh::stopScan();
  }
  bool onKey(const Key& k) override {
    gl::Keys g{};
    g.esc = k.esc; g.enter = k.enter; g.back = k.del; g.tab = k.tab;
    g.fn = k.fn; g.opt = k.opt; g.optAlone = k.optAlone;
    // a Ghostline a fn nelkuli ; . , / -t maga alakitja nyilla a listakon
    g.up = k.fnArrow && k.up; g.down = k.fnArrow && k.down;
    g.left = k.fnArrow && k.left; g.right = k.fnArrow && k.right;
    g.chars = k.chars;
    if (!k.fnArrow && k.chars.empty() && (k.up || k.down || k.left || k.right)) {
      // ismetlesbol jovo sima nyil
      g.up = k.up; g.down = k.down; g.left = k.left; g.right = k.right;
    }
    gl::handleKeys(g);
    if (gl::wantExit) { gl::wantExit = false; return false; }
    return true;
  }
  void update() override { gl::followLink(); gl::huntLoop(inside && gl::scr == gl::SC_HUNT); }
  void draw() override { gl::drawScreen(); }
};
static MeshApp appMesh;

// hatterben: uj uzenet jelzese, ido atvetele a node-tol
static void meshBackground() {
  if (!meshStarted) return;
  mesh::loop();
  if (mesh::takeNewMsgFlag()) {
    if (appMesh.inside && gl::scr == gl::SC_CHAT) {
      mesh::Conv* c = mesh::convFor(gl::chatIsChannel, gl::chatKey, false);
      if (c) mesh::markRead(*c);
    } else {
      toast("Új mesh üzenet", 2500);
    }
    beep(2700, 60);
    delay(80);
    beep(3600, 90);
    extern void wakeScreen();
    wakeScreen();
  }
  if (!timeValid() && mesh::nowEpoch()) {
    struct timeval tv = {(time_t)mesh::nowEpoch(), 0};
    settimeofday(&tv, nullptr);
  }
}
