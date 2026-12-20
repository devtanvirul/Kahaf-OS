"use strict";
const form = document.querySelector("#setup");
const message = document.querySelector("#message");
const button = form.querySelector("button");
form.onsubmit = async event => {
  event.preventDefault();
  const password = document.querySelector("#password").value;
  const size = new TextEncoder().encode(password).length;
  if (size < 12 || size > 256) {
    message.textContent = "Use a password of 12 to 256 bytes.";
    return;
  }
  if (password !== document.querySelector("#repeat").value) {
    message.textContent = "Passwords do not match.";
    return;
  }
  button.disabled = true;
  try {
    const response = await fetch("/api/setup", {
      method:"POST", headers:{"Content-Type":"application/json"},
      body:JSON.stringify({code:document.querySelector("#code").value,password}),
      cache:"no-store", redirect:"error"
    });
    if (!response.ok) {
      message.textContent = response.status === 403 ? "Check the setup code." :
        "Setup unavailable. Check local setup status.";
      return;
    }
    form.reset();
    form.hidden = true;
    message.textContent = "Admin access created. Start the private admin service to sign in.";
  } catch {
    message.textContent = "Check local setup status before retrying.";
  } finally {
    button.disabled = false;
  }
};
