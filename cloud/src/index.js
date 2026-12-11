// MusicBrew's small service on Cloudflare. For now it does one job: it is the address Pop!_OS asks for
// MusicBrew updates.
//
// The signed lists of what is available (a few kilobytes) are published with this Worker as plain files
// under /apt. The packages themselves stay on GitHub Releases: a request for one is passed on there.

const PACKAGE = /^\/apt\/pool\/(v[0-9][0-9A-Za-z.-]*)\/(musicbrew_[0-9A-Za-z._-]+\.deb)$/;

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (request.method !== "GET" && request.method !== "HEAD") return new Response("Not allowed.\n", { status: 405 });
    const pkg = url.pathname.match(PACKAGE);
    if (pkg) return Response.redirect(`${env.RELEASES}/${pkg[1]}/${pkg[2]}`, 302);
    if (url.pathname === "/") return new Response("MusicBrew updates. See https://github.com/adinwalls/MusicBrew\n");
    return env.ASSETS.fetch(request);
  },
};
