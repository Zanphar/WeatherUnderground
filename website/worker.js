// Serves the static site and the download files from the assets directory.
export default {
  async fetch(request, env) {
    return env.ASSETS.fetch(request);
  },
};
