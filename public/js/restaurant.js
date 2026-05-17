if (!auth.isAuthenticated()) {
    window.location.href = 'index.html';
}

const urlParams = new URLSearchParams(window.location.search);
const restaurantId = urlParams.get('id');

if (!restaurantId) {
    window.location.href = 'dashboard.html';
}

const restaurantImages = {
    '1': 'https://images.unsplash.com/photo-1559339352-11d035aa65de?auto=format&fit=crop&q=80&w=2000',
    '2': 'https://images.unsplash.com/photo-1514362545857-3bc16c4c7d1b?auto=format&fit=crop&q=80&w=2000',
    '3': 'https://images.unsplash.com/photo-1517248135467-4c7edcad34c4?auto=format&fit=crop&q=80&w=2000',
    '4': 'https://images.unsplash.com/photo-1473093226795-af9932fe5856?auto=format&fit=crop&q=80&w=2000',
    '5': 'https://images.unsplash.com/photo-1414235077428-338989a2e8c0?auto=format&fit=crop&q=80&w=2000'
};

async function fetchRestaurantDetails() {
    try {
        const res = await fetch(`/api/restaurants/${restaurantId}`);
        const data = await res.json();
        
        document.getElementById('res-name').innerText = data.name;
        document.getElementById('res-cat').innerText = data.category.toUpperCase();
        document.getElementById('res-loc').innerText = data.location;
        
        if (restaurantImages[restaurantId]) {
            document.getElementById('res-hero-img').src = restaurantImages[restaurantId];
        }
    } catch (e) {
        console.error(e);
    }
}

async function fetchReviews() {
    try {
        const res = await fetch(`/api/reviews/restaurant/${restaurantId}`);
        const data = await res.json();
        const container = document.getElementById('reviews-container');

        if (!data || data.length === 0) {
            container.innerHTML = '<p style="opacity: 0.5;">This establishment awaits its first critique. Perhaps yours?</p>';
            return;
        }

        container.innerHTML = data.map(r => `
            <div class="review-pro">
                <div style="display: flex; justify-content: space-between; align-items: flex-start; margin-bottom: 1.5rem;">
                    <div>
                        <span style="font-weight: 600; font-size: 0.8rem; letter-spacing: 0.1em; text-transform: uppercase; color: var(--accent);">${r.username}</span>
                        <p style="font-size: 0.75rem; opacity: 0.4;">${new Date(r.created_at).toLocaleDateString()}</p>
                    </div>
                    <div class="rating-stars">
                        ${'★'.repeat(r.rating)}${'☆'.repeat(5 - r.rating)}
                    </div>
                </div>
                <p style="font-style: italic; opacity: 0.8; font-size: 1.1rem; line-height: 1.6;">"${r.comment}"</p>
                <button class="btn" onclick="followUser(${r.user_id})" style="margin-top: 1.5rem; padding: 0.5rem 1rem; font-size: 0.7rem; border: 1px solid rgba(0,0,0,0.1);">FOLLOW CRITIC</button>
            </div>
        `).join('');
    } catch (e) {
        console.error(e);
    }
}

async function followUser(userId) {
    const res = await fetch('/api/users/follow', {
        method: 'POST',
        headers: { 
            'Content-Type': 'application/json',
            'Authorization': `Bearer ${auth.getToken()}`
        },
        body: JSON.stringify({ following_id: userId })
    });
    if (res.ok) {
        showToast('You are now following this critic.', 'success');
    } else {
        const data = await res.json();
        showToast(data.error, 'error');
    }
}

document.getElementById('review-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const ratingElement = document.querySelector('input[name="rating"]:checked');
    const rating = ratingElement ? ratingElement.value : 5;
    const comment = document.getElementById('review-comment').value;

    const res = await fetch('/api/reviews', {
        method: 'POST',
        headers: { 
            'Content-Type': 'application/json',
            'Authorization': `Bearer ${auth.getToken()}`
        },
        body: JSON.stringify({ restaurant_id: restaurantId, rating, comment })
    });

    if (res.ok) {
        showToast('Review submitted successfully.', 'success');
        setTimeout(() => location.reload(), 1500);
    } else {
        const data = await res.json();
        showToast(data.error, 'error');
    }
});

// Initialize
fetchRestaurantDetails();
fetchReviews();
