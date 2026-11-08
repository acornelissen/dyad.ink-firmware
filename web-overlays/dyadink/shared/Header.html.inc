<header class="brand">
  <a class="skip-link" href="#main">Skip to content</a>
  <div class="brand-inner">
    <a class="brand-link" href="/"
      ><img class="brand-logo" src="/assets/crosspoint-icon.svg" alt="" width="24" height="24" />dyad.ink</a
    >
    <nav class="site-nav" aria-label="Primary">
      <div class="nav-group">
        <span class="nav-label" id="nav-library">Library</span>
        <ul aria-labelledby="nav-library">
          <li><a href="/files">Files</a></li>
          <li><a href="/fonts">Fonts</a></li>
          <li><a href="/plugins">Plugins</a></li>
        </ul>
      </div>
      <div class="nav-group">
        <span class="nav-label" id="nav-device">Device</span>
        <ul aria-labelledby="nav-device">
          <li><a href="/">Status</a></li>
          <li><a href="/settings">Settings</a></li>
        </ul>
      </div>
    </nav>
  </div>
  <div class="brand-rule" aria-hidden="true"></div>
  <h1 class="page-title" id="pageTitle"></h1>
  <script>
    (function () {
      // The server sets cpPlugins=1 on every page while plugins are enabled.
      if (!document.cookie.split('; ').includes('cpPlugins=1')) {
        document.querySelectorAll('.brand a[href="/plugins"]').forEach((a) => a.closest('li').remove());
      }
      const path = location.pathname;
      const titles = { '/': 'Status.', '/files': 'Files.', '/fonts': 'Fonts.', '/plugins': 'Plugins.', '/settings': 'Settings.' };
      document.getElementById('pageTitle').textContent = titles[path] || '';
      const current = document.querySelector('.site-nav a[href="' + path + '"]');
      if (current) current.setAttribute('aria-current', 'page');
    })();
  </script>
</header>
