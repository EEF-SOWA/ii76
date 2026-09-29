// Print the CoreGraphics window ID of a running process's largest on-screen
// window. The Ee1176 editor is a plain NSWindow, and while another app holds a
// system permission dialog the window never becomes frontmost, which makes
// AppleScript's `window 1` unreliable and forces region screenshots to guess the
// window's position. Window ID lookup goes through the window server directly, so
// it works regardless of focus, and the ID can then be handed to:
//
//   screencapture -x -o -l<windowID> out.png
//
// which captures that one window without touching anything else on screen.
//
// Build:
//   swiftc -O tools/window_snapshot.swift -o /tmp/ii76_window_snapshot
// Run:
//   /tmp/ii76_window_snapshot Ee1176
import AppKit
import CoreGraphics
import Foundation

guard CommandLine.arguments.count >= 2 else {
  FileHandle.standardError.write("usage: window_snapshot <process-name>\n".data(using: .utf8)!)
  exit(2)
}

let processName = CommandLine.arguments[1]

func fail(_ message: String) -> Never {
  FileHandle.standardError.write((message + "\n").data(using: .utf8)!)
  exit(1)
}

// The plug-in's standalone app is the only process carrying this name, so a
// localized-name match is enough. A pid_t(0) pid means the bundle was found in
// LaunchServices but has not actually launched yet.
guard let target = NSWorkspace.shared.runningApplications.first(where: {
  $0.localizedName == processName
}) else {
  fail("process not running: \(processName)")
}

let pid = target.processIdentifier
guard pid > 0 else { fail("target has no pid (bundle not launched yet?)") }

guard let windowList = CGWindowListCopyWindowInfo(
  [.optionOnScreenOnly, .excludeDesktopElements],
  kCGNullWindowID) as? [[String: Any]] else {
  fail("CGWindowListCopyWindowInfo returned nothing")
}

// Filter to windows this pid owns, then take the largest by area. The editor is
// far larger than any helper window the runtime may also own, and a large area
// is a better discriminator than the window name, which is not always set.
let owned = windowList.compactMap { info -> (id: Int, area: Double)? in
  guard (info[kCGWindowOwnerPID as String] as? pid_t) == pid,
        let id = info[kCGWindowNumber as String] as? Int,
        let boundsDict = info[kCGWindowBounds as String] as? [String: Any],
        let rect = CGRect(dictionaryRepresentation: boundsDict as CFDictionary)
  else { return nil }
  // Ignore the invisible zero-size helper windows some AppKit runtimes create.
  guard rect.width >= 4, rect.height >= 4 else { return nil }
  return (id, rect.width * rect.height)
}

guard let best = owned.max(by: { $0.area < $1.area }) else {
  fail("no on-screen window owned by pid \(pid)")
}

print(best.id)
