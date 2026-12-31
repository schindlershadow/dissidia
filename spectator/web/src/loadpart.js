// Loads a part of the site (a page's code). After a site update an open tab still asks for the old file names, which are gone: load the page again, once.
const KEY = 'dissidia-reloaded', AGAIN = 60000;
export async function loadPart(load) {
  try { return await load(); } catch (e) {
    let at = NaN; try { at = Number(sessionStorage.getItem(KEY)); sessionStorage.setItem(KEY, String(Date.now())); } catch (x) { /* no storage: no reload, it could go on for ever */ }
    if (Number.isNaN(at) || Date.now() - at < AGAIN) throw e;
    location.reload();
    return new Promise(() => {});      // (the page is on its way out)
  }
}
