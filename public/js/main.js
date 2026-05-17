document.addEventListener('DOMContentLoaded', () => {
    // Create Toast Container if it doesn't exist
    if (!document.querySelector('.toast-container')) {
        const container = document.createElement('div');
        container.className = 'toast-container';
        document.body.appendChild(container);
    }

    const navLinks = document.getElementById('nav-links');
    if (navLinks) {
        if (auth.isAuthenticated()) {
            navLinks.innerHTML = `
                <div style="display: flex; align-items: center; gap: 2rem;">
                    <a href="dashboard.html" style="text-decoration: none; color: inherit; font-weight: 500; font-size: 0.8rem; letter-spacing: 0.1em; text-transform: uppercase;">Discover</a>
                    <button id="logout-btn" class="logout-pro">Sign Out</button>
                </div>
            `;
            // Unified logout listener for all pages
            document.getElementById('logout-btn')?.addEventListener('click', () => {
                showToast('Signing you out...', 'success');
                setTimeout(() => auth.logout(), 1000);
            });
        } else {
            navLinks.innerHTML = `
                <a href="index.html" class="btn btn-primary" style="padding: 0.6rem 2rem; font-size: 0.7rem;">Sign In</a>
            `;
        }
    }
});

window.showToast = (message, type = 'success') => {
    const container = document.querySelector('.toast-container');
    if (!container) return;
    
    const toast = document.createElement('div');
    toast.className = `toast ${type}`;
    toast.innerHTML = `
        <div class="toast-content">${message}</div>
    `;
    container.appendChild(toast);

    setTimeout(() => {
        toast.style.transition = 'all 0.5s cubic-bezier(0.4, 0, 0.2, 1)';
        toast.style.opacity = '0';
        toast.style.transform = 'translateX(100%)';
        setTimeout(() => toast.remove(), 500);
    }, 4000);
};
