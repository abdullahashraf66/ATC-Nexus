/** @type {import('tailwindcss').Config} */
export default {
  content: ['./index.html', './src/**/*.{js,ts,jsx,tsx}'],
  theme: {
    extend: {
      fontFamily: {
        sans: ['Inter', 'system-ui', 'sans-serif'],
        mono: ['JetBrains Mono', 'monospace'],
      },
      colors: {
        atc: {
          bg: '#101715',
          secondary: '#17211F',
          text: '#F0F0EC',
          muted: '#A6B0AB',
          teal: '#36B7AD',
          green: '#42C783',
          amber: '#E6AA50',
          red: '#E66B66',
        },
      },
    },
  },
  plugins: [],
};
