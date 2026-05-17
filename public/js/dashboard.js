if (!auth.isAuthenticated()) {
    window.location.href = 'index.html';
}

const user = auth.getUser();
document.getElementById('welcome-msg').innerHTML = `Welcome back, <span style="color: var(--accent)">${user.username}</span>.`;

const restaurantImages = {
    '1': 'https://images.unsplash.com/photo-1559339352-11d035aa65de?auto=format&fit=crop&q=80&w=800',
    '2': 'https://images.unsplash.com/photo-1514362545857-3bc16c4c7d1b?auto=format&fit=crop&q=80&w=800',
    '3': 'https://images.unsplash.com/photo-1517248135467-4c7edcad34c4?auto=format&fit=crop&q=80&w=800',
    '4': 'https://images.unsplash.com/photo-1473093226795-af9932fe5856?auto=format&fit=crop&q=80&w=800',
    '5': 'https://images.unsplash.com/photo-1414235077428-338989a2e8c0?auto=format&fit=crop&q=80&w=800'
};

function createRestaurantCard(r) {
    const imgUrl = restaurantImages[r.id] || 'https://images.unsplash.com/photo-1514362545857-3bc16c4c7d1b?auto=format&fit=crop&q=80&w=800';
    return `
        <div class="card-pro" onclick="viewRestaurant(${r.id})">
            <img src="${imgUrl}" class="card-img" alt="${r.name}">
            <div class="card-body">
                <span class="badge">${r.category}</span>
                <h4>${r.name}</h4>
                <p style="opacity: 0.6; font-size: 0.9rem;">
                    <svg xmlns="http://www.w3.org/2000/svg" width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" style="margin-right: 4px; vertical-align: middle;"><path d="M20 10c0 6-8 12-8 12s-8-6-8-12a8 8 0 0 1 16 0Z"/><circle cx="12" cy="10" r="3"/></svg>
                    ${r.location}
                </p>
                <div style="margin-top: 2rem; display: flex; justify-content: flex-end;">
                    <svg xmlns="http://www.w3.org/2000/svg" width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="var(--accent)" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M5 12h14"/><path d="m12 5 7 7-7 7"/></svg>
                </div>
            </div>
        </div>
    `;
}

async function fetchRecommendations() {
    try {
        const res = await fetch('/api/recommendations', {
            headers: { 'Authorization': `Bearer ${auth.getToken()}` }
        });
        const data = await res.json();
        const container = document.getElementById('recommendations');
        
        if (!data.recommendations || data.recommendations.length === 0) {
            container.innerHTML = '<p style="opacity: 0.5;">Personalizing your palate. Review more to see matches.</p>';
            return;
        }

        container.innerHTML = data.recommendations.map(r => createRestaurantCard(r)).join('');
    } catch (e) {
        console.error(e);
    }
}

async function fetchFeed() {
    try {
        const res = await fetch('/api/users/feed', {
            headers: { 'Authorization': `Bearer ${auth.getToken()}` }
        });
        const data = await res.json();
        const container = document.getElementById('feed');

        if (!data || data.length === 0) {
            container.innerHTML = '<p style="opacity: 0.5;">Your circle is quiet. Follow fellow foodies to see their journeys.</p>';
            return;
        }

        container.innerHTML = data.map(r => `
            <div class="card-pro">
                <div style="display: flex; justify-content: space-between; align-items: flex-start; margin-bottom: 1.5rem;">
                    <div>
                        <span style="font-weight: 600; font-size: 0.8rem; letter-spacing: 0.1em; text-transform: uppercase; color: var(--accent);">${r.username}</span>
                        <p style="font-size: 0.75rem; opacity: 0.4;">${new Date(r.created_at).toLocaleDateString()}</p>
                    </div>
                    <div style="color: var(--accent); font-size: 0.8rem;">
                        ${'★'.repeat(r.rating)}${'☆'.repeat(5 - r.rating)}
                    </div>
                </div>
                <h4 style="font-size: 1.25rem; margin-bottom: 0.5rem;">${r.restaurant_name}</h4>
                <p style="font-style: italic; opacity: 0.7; font-size: 0.95rem;">"${r.comment}"</p>
            </div>
        `).join('');
    } catch (e) {
        console.error(e);
    }
}

async function searchRestaurants() {
    const query = document.getElementById('search-input').value;
    try {
        const res = await fetch(`/api/restaurants?search=${query}`);
        const data = await res.json();
        const container = document.getElementById('search-results');

        if (data.length === 0) {
            container.innerHTML = '<p style="opacity: 0.5;">No establishments found matching your criteria.</p>';
            return;
        }

        container.innerHTML = data.map(r => createRestaurantCard(r)).join('');
    } catch (e) {
        console.error(e);
    }
}

function viewRestaurant(id) {
    window.location.href = `restaurant.html?id=${id}`;
}

document.getElementById('search-btn').addEventListener('click', searchRestaurants);
document.getElementById('search-input').addEventListener('keypress', (e) => {
    if (e.key === 'Enter') searchRestaurants();
});

// Initialize
fetchRecommendations();
fetchFeed();
searchRestaurants();
