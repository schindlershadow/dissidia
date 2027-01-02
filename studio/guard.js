/* Text from a downloaded mod must never run as script. The values are escaped where the page is built (esc in app.js); this file and the
   Content-Security-Policy in index.html are the net under that. The policy alone lets a frame with srcdoc load a script file out of the mods
   folder (on file:// every local file counts as 'self'), so every string that becomes HTML passes here first, and a tag that can load or run
   something is turned into plain text. The Studio uses none of these tags. Must be the first script of the page. */
if (window.trustedTypes && trustedTypes.createPolicy) {
  trustedTypes.createPolicy('default', {
    createHTML: (s) => s.replace(/<(?=\/?(?:script|iframe|frame|frameset|object|embed|applet|base|meta|link|portal|fencedframe)\b)/gi, '&lt;'),
  });   // no createScript / createScriptURL: setting either from a string throws
}
